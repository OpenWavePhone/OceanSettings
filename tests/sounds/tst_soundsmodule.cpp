#include "SettingsModuleLoader.h"
#include "SettingsModuleRegistry.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>

class SoundsModuleTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_engine.reset(new QQmlEngine);
        m_engine->addImportPath(QStringLiteral(STUB_IMPORT_DIR));
        m_library.reset(create(QStringLiteral(MOCK_DIR "/MockRingtones.qml")));
        m_prompts.reset(create(QStringLiteral(PROMPTS_DIR "/MockPrompts.qml")));
        QVERIFY(m_library && m_prompts);
        m_engine->rootContext()->setContextProperty(QStringLiteral("Ringtones"), m_library.data());
        m_engine->rootContext()->setContextProperty(QStringLiteral("Prompts"), m_prompts.data());
        SettingsModuleRegistry::shared()->setModuleRoot(QStringLiteral(MODULES_DIR));

        QQmlComponent component(m_engine.data());
        component.setData("import OpenWave.Settings 1.0\nSettingsModuleHost { width: 672; height: 900 }",
                          QUrl(QStringLiteral("qrc:/host.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        m_host.reset(qobject_cast<QQuickItem *>(component.create()));
        QVERIFY(m_host);
        m_window.reset(new QQuickWindow);
        m_window->resize(700, 960);
        m_window->setColor(QColor(QStringLiteral("#10181c")));
        m_host->setParentItem(m_window->contentItem());
        m_window->show();
        m_host->setProperty("moduleId", QStringLiteral("com.openwave.settings.sounds"));
        auto *loader = m_host->property("loader").value<SettingsModuleLoader *>();
        QVERIFY2(loader->loaded(), qPrintable(loader->errorString()));
        m_page = loader->item();
        QTRY_VERIFY(find("addRingtone")->y() > 0);
        QVERIFY(calls().contains(QStringLiteral("refresh")));
        m_library->setProperty("calls", QStringList());
    }

    void cleanup()
    {
        m_host.reset();
        m_window.reset();
        SettingsModuleRegistry::shared()->setModuleRoot(QString());
        m_library.reset();
        m_prompts.reset();
        m_engine.reset();
    }

    void showsWhichOneRings()
    {
        QVERIFY(find("ringtone-Waves")->property("chosen").toBool());
        QVERIFY(!find("ringtone-My song")->property("chosen").toBool());
        QVERIFY2(!find("remove-Waves")->isVisible(), "The ones of the system stay");
        QVERIFY(find("remove-My song")->isVisible());
        const QString picture = qEnvironmentVariable("SOUNDS_PICTURE");
        if (!picture.isEmpty())
            QVERIFY(m_window->grabWindow().save(picture));
    }

    void playsAndChooses()
    {
        tap("ringtone-My song");
        QCOMPARE(calls(), (QStringList{QStringLiteral("choose My song"), QStringLiteral("preview My song")}));
        QTRY_VERIFY(find("ringtone-My song")->property("chosen").toBool());
        // The chosen one can be heard again, but there is nothing to change.
        tap("ringtone-My song");
        QCOMPARE(calls().size(), 3);
        QCOMPARE(calls().last(), QStringLiteral("preview My song"));
    }

    void addsOne()
    {
        QVERIFY(find("addRingtone")->isEnabled());
        tap("addRingtone");
        QCOMPARE(calls(), QStringList{QStringLiteral("add")});
        QVERIFY2(!find("addRingtone")->isEnabled(), "One at a time");
        m_library->setProperty("adding", false);
        QMetaObject::invokeMethod(m_library.data(), "added", Q_ARG(QString, QStringLiteral("Beach")), Q_ARG(bool, false));
        const QString done = message();
        QVERIFY(done.contains(QStringLiteral("Beach")));
        QMetaObject::invokeMethod(m_library.data(), "added", Q_ARG(QString, QStringLiteral("Beach")), Q_ARG(bool, true));
        QVERIFY2(message() != done, "It has to say that only a part is used");
    }

    void saysWhyItFailed()
    {
        QMetaObject::invokeMethod(m_library.data(), "errorOccurred", Q_ARG(QString, QStringLiteral("Not a song")));
        QCOMPARE(message(), QStringLiteral("Not a song"));
    }

    void asksBeforeRemoving()
    {
        tap("remove-My song");
        QCOMPARE(m_prompts->property("kind").toString(), QStringLiteral("confirmation"));
        answer("cancelled");
        QVERIFY(calls().isEmpty());
        tap("remove-My song");
        answer("accepted");
        QCOMPARE(calls(), QStringList{QStringLiteral("remove My song")});
        // An answer to somebody else's question.
        answer("accepted");
        QCOMPARE(calls().size(), 1);
    }

    void backClosesTheQuestion()
    {
        QVERIFY(!back());
        tap("remove-My song");
        QVERIFY(back());
        QCOMPARE(m_prompts->property("cancelCount").toInt(), 1);
        QVERIFY(calls().isEmpty());
    }

    void isQuietAfterLeaving()
    {
        tap("ringtone-Waves");
        m_page->setProperty("visible", false);
        QCOMPARE(calls().last(), QStringLiteral("stop"));
    }

    void worksWithoutRingtonesAndWithoutTheService()
    {
        const QString before = status();
        m_library->setProperty("ringtones", QVariantList());
        const QString empty = status();
        QVERIFY(empty != before);
        QVERIFY(find("addRingtone")->isEnabled());
        m_library->setProperty("available", false);
        QVERIFY(status() != empty);
        QVERIFY(!find("addRingtone")->isEnabled());
    }

private:
    QObject *create(const QString &file)
    {
        QQmlComponent component(m_engine.data(), QUrl::fromLocalFile(file));
        if (!component.isReady())
            qWarning("%s", qPrintable(component.errorString()));
        return component.create();
    }

    static QQuickItem *search(QQuickItem *parent, const QString &name)
    {
        if (parent->objectName() == name)
            return parent;
        for (QQuickItem *child : parent->childItems())
            if (QQuickItem *found = search(child, name))
                return found;
        return nullptr;
    }

    QQuickItem *find(const char *name) const { return search(m_host.data(), QString::fromLatin1(name)); }
    QStringList calls() const { return m_library->property("calls").toStringList(); }
    QString message() const { return find("soundsMessage")->property("text").toString(); }
    QString status() const { return find("soundsStatus")->property("text").toString(); }

    bool back()
    {
        QVariant handled;
        QMetaObject::invokeMethod(m_page, "back", Q_RETURN_ARG(QVariant, handled));
        return handled.toBool();
    }

    void answer(const char *result)
    {
        QMetaObject::invokeMethod(m_prompts.data(), "respond", Q_ARG(QVariant, QString::fromLatin1(result)),
                                  Q_ARG(QVariant, QString()));
    }

    void tap(const char *name)
    {
        QQuickItem *item = find(name);
        // On a row, next to its button.
        const QPointF center = item->mapToScene(QPointF(item->width() / 3, item->height() / 2));
        QTest::mouseClick(m_window.data(), Qt::LeftButton, Qt::NoModifier, center.toPoint());
    }

    QScopedPointer<QQmlEngine> m_engine;
    QScopedPointer<QObject> m_library;
    QScopedPointer<QObject> m_prompts;
    QScopedPointer<QQuickItem> m_host;
    QScopedPointer<QQuickWindow> m_window;
    QObject *m_page = nullptr;
};

QTEST_MAIN(SoundsModuleTest)
#include "tst_soundsmodule.moc"
