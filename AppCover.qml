import OpenWave.Cover 1.0

ApplicationCover {
    required property var app
    required property var page
    readonly property string section: {
        const title = page.tabs[page.currentTab] || ""
        return title.charAt(0).toUpperCase() + title.slice(1)
    }
    readonly property var entries: page.searchEntries.filter(entry => entry.tab === page.currentTab)
    readonly property var rows: entries.filter(entry => entry.title.toLowerCase() !== section.toLowerCase())

    window: app
    style: ApplicationCover.List
    headline: section
    detail: !rows.length && entries.length ? entries[0].detail : ""
    lines: rows.map(entry => entry.title)
}
