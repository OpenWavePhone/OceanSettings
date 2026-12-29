#include <gio/gio.h>
#include "RingtoneLibrary.h"
#include "RingtoneFile.h"

#include <OpenWave/OpenWavePortals.h>

#include <QMetaObject>
#include <QVariantMap>

#include <fcntl.h>
#include <unistd.h>

namespace {
constexpr const char *Name = "org.openwave.Audio";
constexpr const char *Path = "/org/openwave/Audio";
constexpr const char *Interface = "org.openwave.Audio1";
}

RingtoneLibrary::RingtoneLibrary(OpenWavePortals *portals, QObject *parent)
    : QObject(parent), m_portals(portals), m_cancel(g_cancellable_new())
{
    m_pool.setMaxThreadCount(1);
    m_bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr);
    if (m_bus) {
        m_subscription = g_dbus_connection_signal_subscribe(m_bus, Name, Interface, "RingtonesChanged", Path, nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection *, const char *, const char *, const char *, const char *, GVariant *, gpointer self) {
                static_cast<RingtoneLibrary *>(self)->refresh();
            }, this, nullptr);
        /* audiod restarts together with the sound server. */
        m_watch = g_bus_watch_name_on_connection(m_bus, Name, G_BUS_NAME_WATCHER_FLAGS_NONE,
            [](GDBusConnection *, const char *, const char *, gpointer self) {
                static_cast<RingtoneLibrary *>(self)->refresh();
            },
            [](GDBusConnection *, const char *, gpointer data) {
                auto *self = static_cast<RingtoneLibrary *>(data);
                self->m_available = false;
                emit self->changed();
            }, this, nullptr);
    }
    if (!m_portals)
        return;
    connect(m_portals, &OpenWavePortals::completed, this, [this](const QVariantList &grants) {
        if (!m_awaitingFile)
            return;
        m_awaitingFile = false;
        auto *grant = grants.size() == 1 ? qobject_cast<PortalGrant *>(grants.first().value<QObject *>()) : nullptr;
        /* The grant goes away with the next request, the copy stays until the song is read. */
        const int descriptor = grant && !grant->directory() ? fcntl(grant->descriptor(), F_DUPFD_CLOEXEC, 3) : -1;
        if (descriptor >= 0)
            import(descriptor, grant->name());
        else
            emit errorOccurred(tr("The file could not be opened."));
        emit changed();
    });
    connect(m_portals, &OpenWavePortals::cancelled, this, [this] {
        m_awaitingFile = false;
        emit changed();
    });
    connect(m_portals, &OpenWavePortals::errorOccurred, this, [this](const QString &message) {
        if (!m_awaitingFile)
            return;
        m_awaitingFile = false;
        emit changed();
        emit errorOccurred(message);
    });
}

RingtoneLibrary::~RingtoneLibrary()
{
    g_cancellable_cancel(m_cancel);
    m_pool.waitForDone();
    if (m_bus) {
        g_dbus_connection_signal_unsubscribe(m_bus, m_subscription);
        g_bus_unwatch_name(m_watch);
        g_object_unref(m_bus);
    }
    g_object_unref(m_cancel);
}

void RingtoneLibrary::call(const char *method, GVariant *arguments, Answer answer, int timeout)
{
    if (!m_bus) {
        if (arguments)
            g_variant_unref(g_variant_ref_sink(arguments));
        answer(nullptr, tr("The sound service is unavailable."));
        return;
    }
    /* After the destructor cancelled it, the answer must not touch this object any more. */
    g_dbus_connection_call(m_bus, Name, Path, Interface, method, arguments, nullptr, G_DBUS_CALL_FLAGS_NO_AUTO_START,
        timeout, m_cancel, [](GObject *bus, GAsyncResult *result, gpointer data) {
            const std::unique_ptr<Answer> callback(static_cast<Answer *>(data));
            GError *error = nullptr;
            GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, &error);
            if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
                if (error && g_dbus_error_is_remote_error(error))
                    g_dbus_error_strip_remote_error(error);
                (*callback)(reply, error ? QString::fromUtf8(error->message) : QString());
            }
            g_clear_pointer(&reply, g_variant_unref);
            g_clear_error(&error);
        }, new Answer(std::move(answer)));
}

void RingtoneLibrary::refresh()
{
    call("GetRingtones", nullptr, [this](GVariant *reply, const QString &) {
        m_available = reply && g_variant_is_of_type(reply, G_VARIANT_TYPE("(sa(sb))"));
        if (m_available) {
            const char *chosen = nullptr;
            GVariantIter *list = nullptr;
            g_variant_get(reply, "(&sa(sb))", &chosen, &list);
            m_chosen = QString::fromUtf8(chosen);
            m_ringtones.clear();
            const char *name = nullptr;
            gboolean added = FALSE;
            while (g_variant_iter_next(list, "(&sb)", &name, &added))
                m_ringtones.append(QVariantMap{{QStringLiteral("name"), QString::fromUtf8(name)},
                                               {QStringLiteral("added"), bool(added)}});
            g_variant_iter_free(list);
        }
        emit changed();
    });
}

void RingtoneLibrary::add()
{
    if (!m_portals || m_portals->busy() || adding())
        return;
    stopPreview();
    m_awaitingFile = true;
    emit changed();
    m_portals->openFile({
        {QStringLiteral("title"), tr("Choose ringtone")},
        {QStringLiteral("mutedTitle"), tr("Choose")},
        {QStringLiteral("primaryTitle"), tr("ringtone")},
        {QStringLiteral("requestIdentifier"), QStringLiteral("settings-ringtone")},
        /* MP3, Ogg and M4A */
        {QStringLiteral("mimeTypes"), QVariantList{QStringLiteral("audio/mpeg"), QStringLiteral("audio/ogg"),
                                                   QStringLiteral("audio/mp4")}},
    });
}

void RingtoneLibrary::import(int descriptor, const QString &fileName)
{
    m_importing = true;
    m_pool.start([this, descriptor, fileName] {
        const RingtoneFile::Result song = RingtoneFile::read(descriptor);
        close(descriptor);
        QMetaObject::invokeMethod(this, [this, song, fileName] {
            if (!song.error.isEmpty()) {
                m_importing = false;
                emit changed();
                emit errorOccurred(song.error);
                return;
            }
            GVariant *bytes = g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, song.wav.constData(),
                                                        gsize(song.wav.size()), 1);
            call("AddRingtone", g_variant_new("(s@ay)", RingtoneFile::nameFor(fileName).toUtf8().constData(), bytes),
                [this, shortened = song.shortened](GVariant *reply, const QString &error) {
                    m_importing = false;
                    emit changed();
                    if (!reply) {
                        emit errorOccurred(error);
                        return;
                    }
                    const char *name = nullptr;
                    g_variant_get(reply, "(&s)", &name);
                    const QString given = QString::fromUtf8(name);
                    choose(given);
                    preview(given);
                    emit added(given, shortened);
                }, 30000);
        }, Qt::QueuedConnection);
    });
}

void RingtoneLibrary::choose(const QString &name)
{
    call("ChooseRingtone", g_variant_new("(s)", name.toUtf8().constData()), [this](GVariant *, const QString &error) {
        if (!error.isEmpty())
            emit errorOccurred(error);
        refresh();
    });
}

void RingtoneLibrary::remove(const QString &name)
{
    stopPreview();
    call("RemoveRingtone", g_variant_new("(s)", name.toUtf8().constData()), [this](GVariant *, const QString &error) {
        if (!error.isEmpty())
            emit errorOccurred(error);
        refresh();
    });
}

void RingtoneLibrary::preview(const QString &name)
{
    call("PreviewRingtone", g_variant_new("(s)", name.toUtf8().constData()), [this](GVariant *, const QString &error) {
        if (!error.isEmpty())
            emit errorOccurred(error);
    });
}

void RingtoneLibrary::stopPreview()
{
    if (m_available)
        call("StopPreview", nullptr, [](GVariant *, const QString &) {});
}
