.pragma library

// Lunar civil dates calculated with 6tail/lunar-javascript v1.7.9
// https://github.com/6tail/lunar-javascript/tree/43ead756ff64110b870d1bc6cd49de852c88277b
// Each LunarYear.getMonthsInYear() yields three values for this table:
// days from January 1 to New Year, the repeated month (0 if none), and
// one bit per month in sequence, starting at bit 0 (30 days if set, else 29).
var years = [
    [40, 0, 0x0ad5],  // 1899
    [30, 8, 0x16d2], [49, 0, 0x0752], [38, 0, 0x0ea5], [28, 5, 0x164a], [46, 0, 0x064b],  // 1900
    [34, 0, 0x0a9b], [24, 4, 0x1556], [43, 0, 0x056a], [32, 0, 0x0b59], [21, 2, 0x1752],  // 1905
    [40, 0, 0x0752], [29, 6, 0x1b25], [48, 0, 0x0b25], [36, 0, 0x0a4b], [25, 5, 0x14ab],  // 1910
    [44, 0, 0x02ad], [33, 0, 0x056b], [22, 2, 0x0b69], [41, 0, 0x0da9], [31, 7, 0x1d92],  // 1915
    [50, 0, 0x0e92], [38, 0, 0x0d25], [27, 5, 0x1a4d], [46, 0, 0x0a56], [35, 0, 0x02b6],  // 1920
    [23, 4, 0x15b5], [43, 0, 0x06d4], [32, 0, 0x0ea9], [22, 2, 0x1e92], [40, 0, 0x0e92],  // 1925
    [29, 6, 0x0d26], [47, 0, 0x052b], [36, 0, 0x0a57], [25, 5, 0x12b6], [44, 0, 0x0b5a],  // 1930
    [34, 0, 0x06d4], [23, 3, 0x0ec9], [41, 0, 0x0749], [30, 7, 0x1693], [49, 0, 0x0a93],  // 1935
    [38, 0, 0x052b], [26, 6, 0x0a5b], [45, 0, 0x0aad], [35, 0, 0x056a], [24, 4, 0x1b55],  // 1940
    [43, 0, 0x0ba4], [32, 0, 0x0b49], [21, 2, 0x1a93], [40, 0, 0x0a95], [28, 7, 0x152d],  // 1945
    [47, 0, 0x0536], [36, 0, 0x0aad], [26, 5, 0x15aa], [44, 0, 0x05b2], [33, 0, 0x0da5],  // 1950
    [23, 3, 0x1d4a], [42, 0, 0x0d4a], [30, 8, 0x0a95], [48, 0, 0x0a97], [38, 0, 0x0556],  // 1955
    [27, 6, 0x0ab5], [45, 0, 0x0ad5], [35, 0, 0x06d2], [24, 4, 0x0ea5], [43, 0, 0x0ea5],  // 1960
    [32, 0, 0x064a], [20, 3, 0x0c97], [39, 0, 0x0a9b], [29, 7, 0x155a], [47, 0, 0x056a],  // 1965
    [36, 0, 0x0b69], [26, 5, 0x1752], [45, 0, 0x0b52], [33, 0, 0x0b25], [22, 4, 0x164b],  // 1970
    [41, 0, 0x0a4b], [30, 8, 0x14ab], [48, 0, 0x02ad], [37, 0, 0x056d], [27, 6, 0x0b69],  // 1975
    [46, 0, 0x0da9], [35, 0, 0x0d92], [24, 4, 0x1d25], [43, 0, 0x0d25], [32, 10, 0x1a4d],  // 1980
    [50, 0, 0x0a56], [39, 0, 0x02b6], [28, 6, 0x05b5], [47, 0, 0x06d5], [36, 0, 0x0ea9],  // 1985
    [26, 5, 0x1e92], [45, 0, 0x0e92], [34, 0, 0x0d26], [22, 3, 0x0a56], [40, 0, 0x0a57],  // 1990
    [30, 8, 0x14d6], [49, 0, 0x035a], [37, 0, 0x06d5], [27, 5, 0x16c9], [46, 0, 0x0749],  // 1995
    [35, 0, 0x0693], [23, 4, 0x152b], [42, 0, 0x052b], [31, 0, 0x0a5b], [21, 2, 0x155a],  // 2000
    [39, 0, 0x056a], [28, 7, 0x1b55], [48, 0, 0x0ba4], [37, 0, 0x0b49], [25, 5, 0x1a93],  // 2005
    [44, 0, 0x0a95], [33, 0, 0x052d], [22, 4, 0x0aad], [40, 0, 0x0ab5], [30, 9, 0x15aa],  // 2010
    [49, 0, 0x05d2], [38, 0, 0x0da5], [27, 6, 0x1d4a], [46, 0, 0x0d4a], [35, 0, 0x0c95],  // 2015
    [24, 4, 0x152e], [42, 0, 0x0556], [31, 0, 0x0ab5], [21, 2, 0x15b2], [40, 0, 0x06d2],  // 2020
    [28, 6, 0x0ea5], [47, 0, 0x0725], [36, 0, 0x064b], [25, 5, 0x0c97], [43, 0, 0x0cab],  // 2025
    [33, 0, 0x055a], [22, 3, 0x0ad6], [41, 0, 0x0b69], [30, 11, 0x1752], [49, 0, 0x0b52],  // 2030
    [38, 0, 0x0b25], [27, 6, 0x1a4b], [45, 0, 0x0a4b], [34, 0, 0x04ab], [23, 5, 0x055b],  // 2035
    [42, 0, 0x05ad], [31, 0, 0x0b6a], [21, 2, 0x1b52], [40, 0, 0x0d92], [29, 7, 0x1d25],  // 2040
    [47, 0, 0x0d25], [36, 0, 0x0a55], [25, 5, 0x14ad], [44, 0, 0x04b6], [32, 0, 0x05b5],  // 2045
    [22, 3, 0x0daa], [41, 0, 0x0ec9], [31, 8, 0x1e92], [49, 0, 0x0e92], [38, 0, 0x0d26],  // 2050
    [27, 6, 0x0a56], [45, 0, 0x0a57], [34, 0, 0x04d6], [23, 4, 0x06d5], [42, 0, 0x0755],  // 2055
    [32, 0, 0x0749], [20, 3, 0x0e93], [39, 0, 0x0693], [28, 7, 0x152b], [47, 0, 0x052b],  // 2060
    [35, 0, 0x0a5b], [25, 5, 0x155a], [44, 0, 0x056a], [33, 0, 0x0b65], [22, 4, 0x174a],  // 2065
    [41, 0, 0x0b4a], [30, 8, 0x1a95], [49, 0, 0x0a95], [37, 0, 0x052d], [26, 6, 0x0aad],  // 2070
    [45, 0, 0x0ab5], [35, 0, 0x05aa], [23, 4, 0x0ba5], [42, 0, 0x0da5], [32, 0, 0x0d4a],  // 2075
    [21, 3, 0x1c95], [39, 0, 0x0c96], [28, 7, 0x194e], [47, 0, 0x0556], [36, 0, 0x0ab5],  // 2080
    [25, 5, 0x15b2], [44, 0, 0x06d2], [33, 0, 0x0ea5], [23, 4, 0x0e4a], [40, 0, 0x068b],  // 2085
    [29, 8, 0x0c97], [48, 0, 0x04ab], [37, 0, 0x055b], [26, 6, 0x0ad6], [45, 0, 0x0b6a],  // 2090
    [35, 0, 0x0752], [24, 4, 0x1725], [42, 0, 0x0b45], [31, 0, 0x0a8b], [20, 2, 0x149b],  // 2095
    [39, 0, 0x04ab]  // 2100
]

function lunar(year, month, day) {
    if (year < 1900 || year > 2100) return null
    const date = Date.UTC(year, month, day)
    let row = years[year - 1899]
    if (date < Date.UTC(year, 0, 1 + row[0])) {
        year--
        row = years[year - 1899]
    }
    const [offset, leap, longMonths] = row
    let remaining = (date - Date.UTC(year, 0, 1 + offset)) / 86400000
    for (let i = 0; i < (leap ? 13 : 12); ++i) {
        const length = 29 + ((longMonths >> i) & 1)
        if (remaining < length)
            return [leap && i >= leap ? i : i + 1, remaining + 1, i === leap && leap > 0]
        remaining -= length
    }
    return null
}

/*
MIT License

Copyright (c) 2018 6tail

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
