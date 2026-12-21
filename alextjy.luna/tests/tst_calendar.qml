import QtTest
import "../CalendarOptions.js" as Options
import "../LunarCalendar.js" as Lunar

TestCase {
    name: "Calendar"

    function test_options() {
        compare(Options.normalize(), Options.defaults)
        compare(Options.normalize({countries: "US", lunar: 0}), Options.defaults)
        const saved = {lunar: false, countries: ["CN", false, "TW", "CN", "ZZ", "GB", "us"]}
        compare(Options.normalize(saved), {lunar: false, countries: ["CN", "TW", "GB"], url: ""})
        compare(saved.countries.length, 7)
        const all = Options.normalize({countries: Options.countries}).countries
        compare(all.length, 250)
        verify(["BR", "CA", "GM", "NZ", "SA", "US", "XK", "ZA"].every(code => all.includes(code)))
    }

    function test_links() {
        compare(Options.normalize({}, " webcal://calendars.icloud.com/holidays/us_en.ics ").url,
            "https://calendars.icloud.com/holidays/us_en.ics")
        const address = "https://calendar.google.com/calendar/ical/en.usa%23holiday/public/basic.ics?v=1"
        compare(Options.subscriptionUrl(address), address)
        for (const value of [0, null, false, "file:///etc/passwd", "http://example.org/holidays",
            "https://user" + "@example.org/calendar", "https://127.0.0.1/calendar.ics",
            "https://example.org/calendar\nanother", "https://example.org:8080/calendar",
            "https://example.org/#feed", "https://example.org/" + "a".repeat(4096)]) {
            compare(Options.subscriptionUrl(value), "")
        }
    }

    function test_lunar_boundaries() {
        compare(Lunar.lunar(1899, 11, 31), null)
        compare(Lunar.lunar(1900, 0, 1), [12, 1, false])
        compare(Lunar.lunar(1900, 0, 31), [1, 1, false])
        compare(Lunar.lunar(2023, 2, 22), [2, 1, true])
        compare(Lunar.lunar(2024, 1, 9), [12, 30, false])
        compare(Lunar.lunar(2024, 1, 10), [1, 1, false])
        compare(Lunar.lunar(2025, 6, 25), [6, 1, true])
        compare(Lunar.lunar(2025, 7, 23), [7, 1, false])
        compare(Lunar.lunar(2026, 1, 17), [1, 1, false])
        compare(Lunar.lunar(2026, 8, 25), [8, 15, false])
        compare(Lunar.lunar(2027, 1, 5), [12, 29, false])
        compare(Lunar.lunar(2027, 1, 6), [1, 1, false])
        compare(Lunar.lunar(2033, 11, 22), [11, 1, true])
        verify(Lunar.lunar(2100, 11, 31))
        compare(Lunar.lunar(2101, 0, 1), null)
    }

    function test_lunar_year_lengths() {
        for (let year = 1899; year < 2100; ++year) {
            const [offset, leap, mask] = Lunar.years[year - 1899]
            let days = 0
            for (let month = 0; month < (leap ? 13 : 12); ++month)
                days += 29 + ((mask >> month) & 1)
            const next = Lunar.years[year - 1899 + 1][0]
            compare(Date.UTC(year, 0, 1 + offset + days), Date.UTC(year + 1, 0, 1 + next))
        }
    }
}
