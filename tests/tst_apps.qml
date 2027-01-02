import QtQuick
import QtTest
import ".."

TestCase {
    name: "AppsPage"
    visible: true
    when: windowShown
    width: 672; height: 1000
    QtObject {
        id: apps
        property bool busy: false
        property bool uninstallBusy: false
        property bool uninstalling: false
        property string requestedUninstall: ""
        signal uninstalled(string appId)
        function requestUninstall(id) { requestedUninstall = id }
        property var calls: []
        property var appAction: ({})
        function clearCache(id) { calls = calls.concat(["cache " + id]) }
        function requestClearData(id) { calls = calls.concat(["data " + id]) }
        function requestForceStop(id) { calls = calls.concat(["stop " + id]) }
        function openAndroidSettings(id, page) { calls = calls.concat(["open " + id + " " + page]) }
        function resetAppAction() { appAction = ({}) }
        function cancelUninstallPrompt() {}
        function loadDetails(id) {}
        function refreshFileTypes() {}
        function clearDefaults(id) {}
        property string storageUsage: "3.17 MiB"
        property var fileTypes: []
        property string fileTypesError: ""
        property string error: ""
        property var applications: [
            {appId: "browser", name: "Browser", trusted: false, icon: "", version: "0.1.0"},
            {appId: "files", name: "Files", trusted: true, icon: ""},
            {appId: "settings", name: "Settings", trusted: true, icon: ""},
            {appId: "webapp", name: "Website", trusted: false, canUninstall: true, icon: ""}]
        function refresh() {}
    }
    QtObject {
        id: policies
        property bool busy: false
        property string error: ""
        property var records: [{application: "browser", permission: "files.read", name: "Browser", label: "Open selected files", state: "denied", trusted: false, supported: true, requestedAt: 1000}]
        function refreshApplications() {}
        function setPermission(application, permission, state) {
            apps.calls = apps.calls.concat([permission + " " + application + " " + state])
            records = records.map(row => row.application === application && row.permission === permission
                ? Object.assign({}, row, {state: state}) : row)
        }
    }
    QtObject {
        id: news
        property bool available: true
        property bool messagesOnLockScreen: false
        property bool doNotDisturb: false
        property var applications: []
        function setApplication(id, on) {
            apps.calls = apps.calls.concat(["app " + id + " " + on])
            applications = applications.map(one => one.id === id ? {id: one.id, name: one.name, on: on} : one)
        }
    }
    QtObject {
        id: stored
        property bool appWakeUps: true
        property bool works: true
        function setAppWakeUps(value) { if (works) appWakeUps = value; return works }
    }
    Component { id: view; AppsPage { width: 672; height: 1000; backend: apps; permissions: policies; preferences: stored; notifications: news; reducedMotion: true } }
    property var page
    function init() { apps.uninstallBusy = false; apps.uninstalling = false; apps.requestedUninstall = ""; apps.calls = []; apps.appAction = ({}); page = createTemporaryObject(view, this); verify(page); wait(10) }
    function test_listsRegularAndSystemApps() {
        verify(findChild(page, "settingsApp_browser")); verify(findChild(page, "settingsApp_files")); verify(findChild(page, "settingsApp_settings"))
    }
    function test_appDetailsAndPermissionsNavigation() {
        mouseClick(findChild(page, "settingsApp_browser"))
        compare(page.depth, 1); compare(page.applicationId, "browser")
        compare(page.requestedPermissions.length, 1)
        mouseClick(findChild(page, "settingsAppPermissions"))
        compare(page.depth, 2)
        const permissions = findChild(page, "settingsAppPermissionsPage")
        compare(permissions.entries.length, 1); compare(permissions.entries[0].state, "denied")
        verify(page.back()); compare(page.depth, 1)
        verify(page.back()); compare(page.depth, 0)
        compare(page.back(), false)
    }
    function test_systemAppWithNoRequests() {
        mouseClick(findChild(page, "settingsApp_settings"))
        compare(page.depth, 1); compare(page.requestedPermissions.length, 0)
        mouseClick(findChild(page, "settingsAppPermissions"))
        const permissions = findChild(page, "settingsAppPermissionsPage")
        verify(permissions.trustedApplication)
        verify(findChild(permissions, "permissionsEmptyState").visible)
    }
    function test_uninstallOnlyForWebApps() {
        page.openApplication(apps.applications[0]); wait(10)
        verify(!findChild(page, "settingsAppUninstall").visible)
        page.openApplication(apps.applications[2]); wait(10)
        verify(!findChild(page, "settingsAppUninstall").visible)
        page.openApplication(apps.applications[3]); wait(10)
        const action = findChild(page, "settingsAppUninstall")
        verify(action.visible); verify(action.enabled)
        const flick = findChild(page, "settingsAppDetails")
        flick.contentY = Math.max(0, flick.contentHeight - flick.height); wait(10)
        mouseClick(action); compare(apps.requestedUninstall, "webapp")
        apps.uninstallBusy = true; verify(!action.enabled)
        compare(action.heading, "Uninstall")
        apps.uninstalling = true; compare(action.heading, "Uninstalling…")
        apps.uninstalled("webapp"); compare(page.depth, 0); compare(page.applicationId, "")
    }
    function test_wakeUpsCanBeTurnedOff() {
        const background = findChild(page, "settingsBackgroundAppsPage")
        verify(!background.visible)
        mouseClick(findChild(page, "settingsAppsBackgroundApps"))
        compare(page.depth, 6); verify(background.visible); compare(background.x, 0)
        const wakeUps = findChild(page, "settingsAppWakeUps")
        verify(wakeUps.checked)
        mouseClick(wakeUps)
        compare(stored.appWakeUps, false); verify(!wakeUps.checked)
        compare(wakeUps.detail, "Sleeping apps look for news only when you open them")
        stored.works = false
        mouseClick(wakeUps)
        verify(!wakeUps.checked)
        stored.works = true
        mouseClick(wakeUps)
        compare(stored.appWakeUps, true); verify(wakeUps.checked)
        mouseClick(findChild(page, "settingsBackgroundAppsBack"))
        compare(page.depth, 0); verify(!background.visible)
        page.openBackgroundApps(); verify(page.back()); compare(page.depth, 0)
    }
    function test_notifications() {
        const before = policies.records
        news.applications = []; news.available = true
        mouseClick(findChild(page, "settingsAppsNotifications"))
        const view = findChild(page, "settingsNotificationsPage")
        compare(page.depth, 7); verify(view.visible); compare(view.x, 0)
        verify(findChild(view, "settingsNotificationsNobody").visible)
        const messages = findChild(view, "settingsNotificationMessages"), still = findChild(view, "settingsDoNotDisturb")
        verify(!messages.checked); mouseClick(messages); verify(news.messagesOnLockScreen); verify(messages.checked)
        mouseClick(still); verify(news.doNotDisturb); verify(news.messagesOnLockScreen)
        news.doNotDisturb = false; verify(!still.checked)
        // The files were allowed and turned off, the browser was refused, and the website was refused before it could send anything.
        news.applications = [{id: "files", name: "Files", on: false}, {id: "browser", name: "Browser", on: true}]
        const refused = id => ({application: id, permission: "notifications", name: id, state: "denied", trusted: false, requestedAt: 5})
        policies.records = before.concat([refused("browser"), refused("webapp"), {application: "quiet", permission: "notifications",
            name: "quiet", state: "denied", trusted: false, requestedAt: 0}])
        const row = id => findChild(view, "settingsNotifications_" + id)
        compare(view.applications.map(one => one.id + " " + one.on), ["browser false", "files false", "webapp false"])
        compare(row("webapp").heading, "Website")
        wait(20)
        mouseClick(row("files")); verify(row("files").checked)
        mouseClick(row("browser")); verify(row("browser").checked)
        view.contentY = Math.max(0, view.contentHeight - view.height); wait(10)
        mouseClick(row("webapp")); verify(row("webapp").checked)
        mouseClick(row("browser")); verify(!row("browser").checked)
        mouseClick(row("webapp")); verify(!row("webapp").checked)
        compare(apps.calls, ["app files true", "notifications browser granted", "app browser true", "notifications webapp granted",
            "app browser false", "notifications webapp denied"])
        news.available = false
        verify(findChild(view, "settingsNotificationsUnavailable").visible); verify(!messages.enabled)
        mouseClick(findChild(view, "settingsNotificationsBack")); compare(page.depth, 0)
        page.openNotifications(); verify(page.back()); compare(page.depth, 0)
        policies.records = before; news.available = true; news.messagesOnLockScreen = false
    }
    function test_leavingTabResetsNavigation() {
        page.openApplication(apps.applications[0]); page.depth = 2; page.visible = false
        compare(page.depth, 0); compare(page.applicationId, "")
    }

    function test_detailsPageShowsHeaderAndTwoSettings() {
        mouseClick(findChild(page, "settingsApp_browser"))
        compare(findChild(page, "settingsAppHeaderName").text, "Browser")
        compare(findChild(page, "settingsAppHeaderId").text, "browser")
        compare(findChild(page, "settingsAppHeaderVersion").text, "Version 0.1.0")
        compare(findChild(page, "settingsAppHeaderStorage").text, "3.17 MiB")
        compare(findChild(page, "settingsAppDefaults").detail, "Choose which app opens each type of file")
        compare(findChild(page, "settingsAppPermissions").detail, "Change declared or requested permissions")
        compare(findChild(page, "settingsAppDetailsBack").heading, "‹ Browser")
        verify(!findChild(page, "settingsAppUninstall").visible)
    }

    function test_androidAppUsesItsPackageAndHidesUnavailableStorage() {
        const original = apps.applications
        apps.applications = [{appId: "org.openwave.android.org.example.browser", androidPackage: "org.example.browser", kind: "android", name: "Example", trusted: false, icon: ""}]
        apps.storageUsage = "Unavailable"
        page.destroy(); page = createTemporaryObject(view, this); wait(10)
        mouseClick(findChild(page, "settingsApp_org.openwave.android.org.example.browser"))
        compare(findChild(page, "settingsAppHeaderId").text, "org.example.browser")
        compare(findChild(page, "settingsAppHeaderVersion").text, "Android app")
        verify(!findChild(page, "settingsAppHeaderStorage").visible)
        verify(findChild(page, "settingsAppDefaults"))
        verify(findChild(page, "settingsAppPermissions"))
        apps.applications = original
        apps.storageUsage = "3.17 MiB"
    }

    function press(name) {
        const row = findChild(page, name)
        verify(row.visible, name); verify(row.enabled, name)
        row.clicked()
    }
    function test_storageAndStopRowsForOrdinaryApps() {
        page.openApplication(apps.applications[0]); wait(10)
        verify(!findChild(page, "settingsAppAndroidSettings").visible)
        press("settingsAppClearCache"); press("settingsAppClearData"); press("settingsAppForceStop")
        compare(apps.calls.join(","), "cache browser,data browser,stop browser")
        apps.appAction = ({appId: "browser", name: "cache", state: "working"})
        compare(findChild(page, "settingsAppClearCache").detail, "Clearing cache…")
        verify(!findChild(page, "settingsAppClearData").enabled)
        apps.appAction = ({appId: "browser", name: "cache", state: "done"})
        compare(findChild(page, "settingsAppClearCache").detail, "Cache cleared")
        verify(findChild(page, "settingsAppClearData").enabled)
    }
    function test_finishedActionRestoresTheDescription() {
        page.actionResultDuration = 30
        page.openApplication(apps.applications[0]); wait(10)
        const row = findChild(page, "settingsAppForceStop")
        const idle = row.detail
        apps.appAction = ({appId: "browser", name: "stop", state: "working"}); wait(80)
        compare(row.detail, "Stopping…")
        apps.appAction = ({appId: "browser", name: "stop", state: "done"})
        compare(row.detail, "App stopped")
        tryCompare(row, "detail", idle)
    }
    function test_settingsShellAndPlainLinuxAppsCannotBeCleared() {
        for (const application of [{appId: "com.openwave.settings", name: "Settings"}, {appId: "com.openwave.shell", name: "Ocean"},
                                   {appId: "tool", name: "Tool", kind: "linux"}]) {
            page.openApplication(application); wait(10)
            verify(!findChild(page, "settingsAppClearCache").visible, application.appId)
            verify(!findChild(page, "settingsAppClearData").visible, application.appId)
            verify(!findChild(page, "settingsAppForceStop").visible, application.appId)
        }
    }
    function test_androidAppOpensAndroidScreens() {
        const id = "org.openwave.android.org.example.browser"
        page.openApplication({appId: id, androidPackage: "org.example.browser", kind: "android", name: "Example"}); wait(10)
        press("settingsAppAndroidSettings"); press("settingsAppPermissions")
        compare(apps.calls.join(","), "open " + id + " settings,open " + id + " permissions")
        compare(page.depth, 1)
        press("settingsAppClearData"); compare(apps.calls[2], "data " + id)
    }
    function test_backTitleStaysWhileTheDetailsScroll() {
        page.height = 600
        page.openApplication(apps.applications[0]); wait(10)
        const flick = findChild(page, "settingsAppDetails"), title = findChild(page, "settingsAppDetailsBack")
        const before = title.mapToItem(page, 0, 0).y
        verify(flick.contentHeight > flick.height)
        flick.contentY = flick.contentHeight - flick.height
        compare(title.mapToItem(page, 0, 0).y, before)
        mouseClick(title); compare(page.depth, 0)
    }
}
