#pragma once

#include <QObject>
#include <QPointer>
#include <QThreadPool>
#include <QVariantList>

#include <functional>
#include <memory>

class OpenWavePortals;
typedef struct _GDBusConnection GDBusConnection;
typedef struct _GCancellable GCancellable;
typedef struct _GVariant GVariant;

/* The ringtones that audiod keeps, for the Sounds page. */
class RingtoneLibrary : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /* {name, added}: only the added ones can be removed. */
    Q_PROPERTY(QVariantList ringtones READ ringtones NOTIFY changed)
    Q_PROPERTY(QString chosen READ chosen NOTIFY changed)
    Q_PROPERTY(bool adding READ adding NOTIFY changed)

public:
    explicit RingtoneLibrary(OpenWavePortals *portals, QObject *parent = nullptr);
    ~RingtoneLibrary() override;

    bool available() const { return m_available; }
    QVariantList ringtones() const { return m_ringtones; }
    QString chosen() const { return m_chosen; }
    bool adding() const { return m_awaitingFile || m_importing; }

    Q_INVOKABLE void refresh();
    /* Asks for an MP3, Ogg or M4A file and makes it the ringtone. */
    Q_INVOKABLE void add();
    Q_INVOKABLE void choose(const QString &name);
    Q_INVOKABLE void remove(const QString &name);
    Q_INVOKABLE void preview(const QString &name);
    Q_INVOKABLE void stopPreview();

signals:
    void changed();
    void added(const QString &name, bool shortened);
    void errorOccurred(const QString &message);

private:
    using Answer = std::function<void(GVariant *reply, const QString &error)>;
    void call(const char *method, GVariant *arguments, Answer answer, int timeout = 5000);
    void import(int descriptor, const QString &fileName);

    QPointer<OpenWavePortals> m_portals;
    GDBusConnection *m_bus = nullptr;
    GCancellable *m_cancel = nullptr;
    unsigned m_subscription = 0;
    unsigned m_watch = 0;
    QThreadPool m_pool;
    QVariantList m_ringtones;
    QString m_chosen;
    bool m_available = false;
    bool m_awaitingFile = false;
    bool m_importing = false;
};
