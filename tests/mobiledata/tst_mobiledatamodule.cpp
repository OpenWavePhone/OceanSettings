#include "SettingsModuleLoader.h"
#include "SettingsModuleRegistry.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>

namespace {
const QString MobileDataId = QStringLiteral("com.openwave.settings.mobiledata");
}

class MobileDataModuleTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_engine.reset(new QQmlEngine);
        m_engine->addImportPath(QStringLiteral(STUB_IMPORT_DIR));
        m_backend.reset(create(QStringLiteral(MOCK_DIR "/MockConnectivity.qml")));
        m_prompts.reset(create(QStringLiteral(PROMPTS_DIR "/MockPrompts.qml")));
        QVERIFY(m_backend && m_prompts);
        m_engine->rootContext()->setContextProperty(QStringLiteral("Connectivity"), m_backend.data());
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
        m_host->setParentItem(m_window->contentItem());
        m_window->show();
        m_host->setProperty("moduleId", MobileDataId);
        auto *loader = m_host->property("loader").value<SettingsModuleLoader *>();
        QVERIFY2(loader->loaded(), qPrintable(loader->errorString()));
        m_page = loader->item();
        // Until the first layout, the status text lies on top of the switch.
        QTRY_VERIFY(find("mobileDataStatus")->y() > 0);
        QTRY_COMPARE(calls(), QStringList{QStringLiteral("load")});
    }

    void cleanup()
    {
        m_host.reset();
        m_window.reset();
        SettingsModuleRegistry::shared()->setModuleRoot(QString());
        m_backend.reset();
        m_prompts.reset();
        m_engine.reset();
    }

    void showsTheNetworkAndTheAccessPoint()
    {
        QCOMPARE(find("mobileDataStatus")->property("text").toString(), QStringLiteral("Mobile data is off."));
        QCOMPARE(find("mobileDataNetwork")->property("detail").toString(), QStringLiteral("OpenTel, signal 80%"));
        QCOMPARE(find("mobileDataAccessPoint")->property("detail").toString(), QStringLiteral("internet"));
        QVERIFY(!find("mobileDataSwitch")->property("checked").toBool());
        report({{QStringLiteral("operator"), QString()}});
        QCOMPARE(find("mobileDataNetwork")->property("detail").toString(), QStringLiteral("No network"));
        m_backend->setProperty("accessPoint", QVariantMap());
        QCOMPARE(find("mobileDataAccessPoint")->property("detail").toString(), QStringLiteral("Not set"));
    }

    void switchesMobileDataAndFollowsTheModem()
    {
        tap("mobileDataSwitch");
        QCOMPARE(calls().last(), QStringLiteral("data true"));
        QVERIFY2(find("mobileDataSwitch")->property("checked").toBool(), "It must not jump back while the modem works");
        for (const char *state : {"NoAccessPoint", "Waiting", "Connecting", "Connected"}) {
            report({{QStringLiteral("state"), QString::fromLatin1(state)}});
            QVERIFY2(find("mobileDataSwitch")->property("checked").toBool(), state);
        }
        report({{QStringLiteral("state"), QStringLiteral("Off")}});
        QVERIFY(!find("mobileDataSwitch")->property("checked").toBool());
        QCOMPARE(calls().filter(QStringLiteral("data ")).size(), 1);
    }

    void goesBackWhenTheChangeFails()
    {
        tap("mobileDataSwitch");
        QVERIFY(find("mobileDataSwitch")->property("checked").toBool());
        QMetaObject::invokeMethod(m_backend.data(), "errorOccurred", Q_ARG(QString, QStringLiteral("No luck")));
        QVERIFY(!find("mobileDataSwitch")->property("checked").toBool());
        QCOMPARE(find("mobileDataError")->property("text").toString(), QStringLiteral("No luck"));
    }

    void allowsRoaming()
    {
        tap("mobileDataRoaming");
        QCOMPARE(calls().last(), QStringLiteral("roaming true"));
        report({{QStringLiteral("roaming"), true}});
        QVERIFY(find("mobileDataRoaming")->property("checked").toBool());
        tap("mobileDataRoaming");
        QCOMPARE(calls().last(), QStringLiteral("roaming false"));
    }

    void savesTheAccessPoint()
    {
        tap("mobileDataAccessPoint");
        QCOMPARE(m_prompts->property("kind").toString(), QStringLiteral("form"));
        const QVariantMap fields = m_prompts->property("options").toMap().value(QStringLiteral("fields")).toMap();
        QCOMPARE(fields.value(QStringLiteral("name")).toMap().value(QStringLiteral("initialText")).toString(),
                 QStringLiteral("internet"));
        QCOMPARE(fields.value(QStringLiteral("user")).toMap().value(QStringLiteral("initialText")).toString(),
                 QStringLiteral("me"));
        QVERIFY(fields.value(QStringLiteral("password")).toMap().value(QStringLiteral("secret")).toBool());
        QVERIFY(!fields.value(QStringLiteral("password")).toMap().contains(QStringLiteral("initialText")));
        answer(QStringLiteral("accepted"), {{QStringLiteral("name"), QStringLiteral(" web.example ")},
                                            {QStringLiteral("user"), QStringLiteral("you")},
                                            {QStringLiteral("password"), QStringLiteral("secret")}});
        QCOMPARE(calls().last(), QStringLiteral("save web.example|you|secret"));

        const int before = calls().size();
        tap("mobileDataAccessPoint");
        answer(QStringLiteral("cancelled"), {});
        tap("mobileDataAccessPoint");
        answer(QStringLiteral("accepted"), {{QStringLiteral("name"), QStringLiteral("  ")}});
        QCOMPARE(calls().size(), before);
        QVERIFY(!find("mobileDataError")->property("text").toString().isEmpty());
    }

    void saysThatNothingWasSavedWithoutAModem()
    {
        tap("mobileDataAccessPoint");
        report({{QStringLiteral("modem"), false}, {QStringLiteral("sim"), false},
                {QStringLiteral("state"), QStringLiteral("Unavailable")}});
        answer(QStringLiteral("accepted"), {{QStringLiteral("name"), QStringLiteral("web.example")}});
        QVERIFY(calls().filter(QStringLiteral("save")).isEmpty());
        QVERIFY(!find("mobileDataError")->property("text").toString().isEmpty());
    }

    void followsAnAccessPointSetElsewhere()
    {
        report({{QStringLiteral("state"), QStringLiteral("NoAccessPoint")}});
        QTRY_COMPARE(calls().size(), 2);
        report({{QStringLiteral("state"), QStringLiteral("Connecting")}});
        QTRY_COMPARE(calls().size(), 3);
        QCOMPARE(calls().last(), QStringLiteral("load"));
    }

    void backClosesTheForm()
    {
        QVariant handled;
        QMetaObject::invokeMethod(m_page, "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(!handled.toBool());
        tap("mobileDataAccessPoint");
        QMetaObject::invokeMethod(m_page, "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QCOMPARE(m_prompts->property("cancelCount").toInt(), 1);
    }

    void waitsForASimCard()
    {
        const auto loads = [this] { return calls().filter(QStringLiteral("load")).size(); };
        const auto before = loads();
        report({{QStringLiteral("sim"), false}, {QStringLiteral("state"), QStringLiteral("Unavailable")}});
        for (const char *name : {"mobileDataSwitch", "mobileDataRoaming", "mobileDataAccessPoint"})
            QVERIFY2(!find(name)->isEnabled(), name);
        QVERIFY(!find("mobileDataNetwork")->isVisible());
        report({{QStringLiteral("sim"), true}, {QStringLiteral("state"), QStringLiteral("Off")}});
        QVERIFY(find("mobileDataSwitch")->isEnabled());
        QTRY_COMPARE(loads(), before + 1);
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
    QStringList calls() const { return m_backend->property("calls").toStringList(); }

    void report(const QVariantMap &what)
    {
        QMetaObject::invokeMethod(m_backend.data(), "report", Q_ARG(QVariant, QVariant(what)));
    }

    void answer(const QString &result, const QVariantMap &values)
    {
        QMetaObject::invokeMethod(m_prompts.data(), "respondFields", Q_ARG(QVariant, result),
                                  Q_ARG(QVariant, QVariant(values)));
    }

    void tap(const char *name)
    {
        QQuickItem *item = find(name);
        const QPointF center = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
        QTest::mouseClick(m_window.data(), Qt::LeftButton, Qt::NoModifier, center.toPoint());
    }

    QScopedPointer<QQmlEngine> m_engine;
    QScopedPointer<QObject> m_backend;
    QScopedPointer<QObject> m_prompts;
    QScopedPointer<QQuickItem> m_host;
    QScopedPointer<QQuickWindow> m_window;
    QObject *m_page = nullptr;
};

QTEST_MAIN(MobileDataModuleTest)
#include "tst_mobiledatamodule.moc"
