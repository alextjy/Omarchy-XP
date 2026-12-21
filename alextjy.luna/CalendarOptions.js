.pragma library

// ISO 3166-1 alpha-2 plus Kosovo. Keep stored IDs independent of the
// language of the search results and the provider's calendar identifiers.
var countries = (
    "AD AE AF AG AI AL AM AO AQ AR AS AT AU AW AX AZ BA BB BD BE BF BG BH BI BJ BL BM BN BO BQ BR BS BT BV BW BY BZ " +
    "CA CC CD CF CG CH CI CK CL CM CN CO CR CU CV CW CX CY CZ DE DJ DK DM DO DZ EC EE EG EH ER ES ET FI FJ FK FM FO FR " +
    "GA GB GD GE GF GG GH GI GL GM GN GP GQ GR GS GT GU GW GY HK HM HN HR HT HU ID IE IL IM IN IO IQ IR IS IT " +
    "JE JM JO JP KE KG KH KI KM KN KP KR KW KY KZ LA LB LC LI LK LR LS LT LU LV LY " +
    "MA MC MD ME MF MG MH MK ML MM MN MO MP MQ MR MS MT MU MV MW MX MY MZ NA NC NE NF NG NI NL NO NP NR NU NZ " +
    "OM PA PE PF PG PH PK PL PM PN PR PS PT PW PY QA RE RO RS RU RW SA SB SC SD SE SG SH SI SJ SK SL SM SN SO SR SS ST SV SX SY SZ " +
    "TC TD TF TG TH TJ TK TL TM TN TO TR TT TV TW TZ UA UG UM US UY UZ VA VC VE VG VI VN VU WF WS XK YE YT ZA ZM ZW"
).split(" ")

var defaults = {lunar: true, countries: [], url: ""}

function subscriptionUrl(input) {
    if (typeof input !== "string") return ""
    const url = input.trim().replace(/^(webcal|https):\/\//i, "https://")
    if (url.length > 4096 || /[\s\\#\x00-\x1f\x7f]/.test(url)) return ""
    const match = /^https:\/\/([^/?@:]+)(?::443)?\/.+$/.exec(url)
    if (!match || !match[1].includes(".") || !/[a-z]$/i.test(match[1])) return ""
    const labels = match[1].split(".")
    if (labels.some(label => !/^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/i.test(label))) return ""
    return url
}

function normalize(saved, url) {
    const selected = Array.isArray(saved?.countries) ? saved.countries : defaults.countries
    return {
        lunar: typeof saved?.lunar === "boolean" ? saved.lunar : defaults.lunar,
        countries: selected.filter((code, i) => countries.includes(code) && selected.indexOf(code) === i),
        url: subscriptionUrl(url)
    }
}

function lunarDate(date, strings, shortForm) {
    if (!date) return ""
    const [month, day, leap] = date
    let label = strings.t("calendar.months").split(" ")[month - 1]
    if (leap) label = strings.t("calendar.leap").arg(label)
    const name = strings.t("calendar.days").split(" ")[day - 1]
    if (shortForm && strings.language.split("-")[0] === "zh")
        return day === 1 ? label : name
    return strings.t(shortForm ? "calendar.shortDate" : "calendar.fullDate").arg(label).arg(name)
}
