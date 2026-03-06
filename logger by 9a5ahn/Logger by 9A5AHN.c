/*
 * ╔══════════════════════════════════════════════════════════════╗
 * ║         HAM RADIO QSO LOGGER v2.0 — Advanced Edition         ║
 * ║              Amateur Radio Contact Log System                ║
 * ╠══════════════════════════════════════════════════════════════╣
 * ║  Author / Operator : 9A5AHN                                  ║
 * ║  Version           : 2.0                                     ║
 * ║                                                              ║
 * ║  Features:                                                   ║
 * ║    • ANSI color terminal UI with box-drawing characters      ║
 * ║    • Maidenhead grid square support & validation             ║
 * ║    • ITU/CQ zone + continent tracking                        ║
 * ║    • DXCC prefix / country lookup (70+ entities)             ║
 * ║    • QSL status tracking (Bureau/Direct/eQSL/LoTW)           ║
 * ║    • Contest mode with serial number exchange                ║
 * ║    • Duplicate QSO detection                                 ║
 * ║    • Multi-field advanced search & filter                    ║
 * ║    • Sort log by any column                                  ║
 * ║    • Export to ADIF 3.1.0 and CSV                            ║
 * ║    • Multiple timestamped auto-backups                       ║
 * ║    • Log integrity check (CRC-32)                            ║
 * ║    • Session statistics with ASCII bar charts                ║
 * ║    • Propagation condition notes per QSO                     ║
 * ║    • Satellite / ISS contact support                         ║
 * ║    • Pagination for large logs                               ║
 * ║    • Persistent config file (.hamlogrc)                      ║
 * ╚══════════════════════════════════════════════════════════════╝
 *
 *  73 de 9A5AHN
 */

 /* Must be defined before any #include on MSVC to suppress deprecation spam */
#if defined(_MSC_VER) || defined(_WIN32)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <stdint.h>
#include <stddef.h>

/* ── Cross-platform compatibility ─────────────────────────────────── */
#ifdef _MSC_VER
    /* MSVC: disable secure-function warnings, use _s variants below  */
#define _CRT_SECURE_NO_WARNINGS
#pragma warning(disable: 4996)   /* deprecated CRT functions       */
#pragma warning(disable: 4244)   /* conversion, possible data loss  */
#pragma warning(disable: 4267)   /* size_t to int conversion        */
#pragma warning(disable: 4101)   /* unreferenced local variable     */
/* MSVC has no stdbool.h before C99 mode — define manually          */
#ifndef __cplusplus
typedef int bool;
#define true  1
#define false 0
#endif
/* strcasecmp / strncasecmp → _stricmp / _strnicmp on MSVC         */
#define strcasecmp(a,b)    _stricmp((a),(b))
#define strncasecmp(a,b,n) _strnicmp((a),(b),(n))
/* POSIX mkdir takes one arg on Windows */
#include <direct.h>
#define HAM_MKDIR(d)  _mkdir(d)
/* Thread-safe time helpers for MSVC */
static struct tm* ham_gmtime(const time_t* t, struct tm* buf) {
    gmtime_s(buf, t); return buf;
}
static struct tm* ham_localtime(const time_t* t, struct tm* buf) {
    localtime_s(buf, t); return buf;
}
/* List backups on Windows */
#define LIST_BACKUPS()  system("dir /b /o-d backups\\*.bak 2>nul || echo (none)")
/* snprintf is _snprintf on very old MSVC */
#if _MSC_VER < 1900
#define snprintf _snprintf
#endif
#else
    /* GCC / Clang */
#include <stdbool.h>
#pragma GCC diagnostic ignored "-Wunused-result"
#pragma GCC diagnostic ignored "-Wstringop-truncation"
#include <sys/stat.h>
#define HAM_MKDIR(d)  mkdir((d), 0755)
static struct tm* ham_gmtime(const time_t* t, struct tm* buf) {
    struct tm* r = gmtime(t); if (r) *buf = *r; return buf;
}
static struct tm* ham_localtime(const time_t* t, struct tm* buf) {
    struct tm* r = localtime(t); if (r) *buf = *r; return buf;
}
#define LIST_BACKUPS()  system("ls -1t backups/*.bak 2>/dev/null || echo '  (none)'")
/* strcasecmp / strncasecmp live in strings.h on POSIX */
#include <strings.h>
#endif

/* ─────────────────────────── ANSI COLORS ─────────────────────────── */
#define RESET       "\033[0m"
#define BOLD        "\033[1m"
#define DIM         "\033[2m"
#define RED         "\033[31m"
#define GREEN       "\033[32m"
#define YELLOW      "\033[33m"
#define BLUE        "\033[34m"
#define MAGENTA     "\033[35m"
#define CYAN        "\033[36m"
#define WHITE       "\033[37m"
#define BG_RED      "\033[41m"
#define BG_CYAN     "\033[46m"
#define BRIGHT_CYAN "\033[96m"
#define BRIGHT_YEL  "\033[93m"
#define BRIGHT_GRN  "\033[92m"
#define BRIGHT_RED  "\033[91m"
#define BRIGHT_MAG  "\033[95m"

/* ─────────────────────────── CONSTANTS ───────────────────────────── */
#define MAX_CALLSIGN  20
#define MAX_NAME      50
#define MAX_QTH      100
#define MAX_NOTES    300
#define MAX_MODE      15
#define MAX_BAND      10
#define MAX_GRID       8
#define MAX_COUNTRY   50
#define MAX_CONTINENT  3
#define MAX_SAT_NAME  30
#define MAX_CONTEST   40
#define MAX_SERIAL    12
#define MAX_PROP      50
#define FILENAME      "qso_log.dat"
#ifdef _WIN32
#define BACKUP_DIR    "backups\\"
#else
#define BACKUP_DIR    "backups/"
#endif
#define CONFIG_FILE   ".hamlogrc"
#define PAGE_SIZE     20
#define VERSION       "2.0"
#define OPERATOR      "9A5AHN"

/* ─────────────────────────── QSL STATUS ─────────────────────────── */
typedef enum {
    QSL_NONE = 0,
    QSL_BUREAU = 1,
    QSL_DIRECT = 2,
    QSL_EQSL = 3,
    QSL_LOTW = 4,
    QSL_DIGITAL = 5
} QSLStatus;

static const char* QSL_LABELS[] = {
    "None", "Bureau", "Direct", "eQSL", "LoTW", "Digital"
};

/* ────────────────────────── SORT FIELDS ────────────────────────── */
typedef enum {
    SORT_ID = 0, SORT_CALLSIGN, SORT_DATE, SORT_BAND,
    SORT_MODE, SORT_FREQ, SORT_COUNTRY, SORT_RST
} SortField;

/* ────────────────────────── QSO STRUCTURE ───────────────────────── */
typedef struct {
    int        id;
    char       callsign[MAX_CALLSIGN];
    char       date[11];               /* YYYY-MM-DD */
    char       time_utc[6];            /* HH:MM      */
    char       band[MAX_BAND];
    char       mode[MAX_MODE];
    int        rst_sent;
    int        rst_received;
    char       name[MAX_NAME];
    char       qth[MAX_QTH];
    char       notes[MAX_NOTES];
    double     frequency;              /* MHz */
    int        power;                  /* watts */
    char       grid[MAX_GRID];
    char       country[MAX_COUNTRY];
    char       continent[MAX_CONTINENT];
    int        cq_zone;
    int        itu_zone;
    QSLStatus  qsl_sent;
    QSLStatus  qsl_rcvd;
    int        is_contest;
    char       contest_name[MAX_CONTEST];
    char       serial_sent[MAX_SERIAL];
    char       serial_rcvd[MAX_SERIAL];
    int        is_satellite;
    char       sat_name[MAX_SAT_NAME];
    char       propagation[MAX_PROP];
    uint32_t   checksum;
} QSO;

/* ──────────────────────── CONFIG STRUCTURE ──────────────────────── */
typedef struct {
    char operator_call[MAX_CALLSIGN];
    char operator_name[MAX_NAME];
    char home_grid[MAX_GRID];
    int  default_power;
    int  use_color;
    int  auto_backup;
    int  contest_mode;
    int  page_size;
} Config;

/* ─────────────────────── DXCC PREFIX TABLE ─────────────────────── */
typedef struct {
    char prefix[8];
    char country[MAX_COUNTRY];
    char continent[MAX_CONTINENT];
    int  cq_zone;
    int  itu_zone;
} DXCCEntry;

static const DXCCEntry DXCC_TABLE[] = {
    /* ── longer/specific prefixes first for correct longest-match ── */

    /* Special / unique prefixes */
    {"HB0",  "Liechtenstein",          "EU", 14, 28},
    {"HB9",  "Switzerland",            "EU", 14, 28},
    {"JD1",  "Minami Torishima",       "OC", 27, 90},
    {"JD/O", "Ogasawara",              "AS", 25, 45},
    {"KH0",  "Mariana Islands",        "OC", 27, 64},
    {"KH1",  "Baker & Howland Is.",    "OC", 31, 61},
    {"KH2",  "Guam",                   "OC", 27, 64},
    {"KH3",  "Johnston Island",        "OC", 31, 61},
    {"KH4",  "Midway Island",          "OC", 31, 61},
    {"KH5",  "Palmyra & Jarvis Is.",   "OC", 31, 61},
    {"KH6",  "Hawaii",                 "OC", 31, 61},
    {"KH7",  "Kure Island",            "OC", 31, 61},
    {"KH8",  "American Samoa",         "OC", 32, 62},
    {"KH9",  "Wake Island",            "OC", 31, 65},
    {"KL",   "Alaska",                 "NA",  1,  1},
    {"KP1",  "Navassa Island",         "NA",  8, 11},
    {"KP2",  "US Virgin Islands",      "NA",  8, 11},
    {"KP4",  "Puerto Rico",            "NA",  8, 11},
    {"KP5",  "Desecheo Island",        "NA",  8, 11},
    {"UA2",  "Kaliningrad",            "EU", 15, 29},
    {"UA9",  "Asiatic Russia",         "AS", 17, 30},
    {"UA0",  "Asiatic Russia",         "AS", 17, 30},
    {"VP2E", "Anguilla",               "NA",  8, 11},
    {"VP2M", "Montserrat",             "NA",  8, 11},
    {"VP2V", "British Virgin Is.",     "NA",  8, 11},
    {"VP5",  "Turks & Caicos Is.",     "NA",  8, 11},
    {"VP6",  "Pitcairn Island",        "OC", 32, 63},
    {"VP8",  "Falkland Islands",       "SA", 13, 16},
    {"VP9",  "Bermuda",                "NA",  5,  11},
    {"VK0H", "Heard Island",           "AF", 29, 68},
    {"VK0M", "Macquarie Island",       "OC", 30, 60},
    {"VK9C", "Cocos (Keeling) Is.",    "OC", 29, 54},
    {"VK9L", "Lord Howe Island",       "OC", 30, 60},
    {"VK9M", "Mellish Reef",           "OC", 30, 55},
    {"VK9N", "Norfolk Island",         "OC", 32, 60},
    {"VK9W", "Willis Island",          "OC", 30, 55},
    {"VK9X", "Christmas Island",       "OC", 29, 54},
    {"XT",   "Burkina Faso",           "AF", 35, 46},
    {"ZK3",  "Tokelau Islands",        "OC", 31, 62},
    {"ZL7",  "Chatham Islands",        "OC", 32, 60},
    {"ZL8",  "Kermadec Islands",       "OC", 32, 60},
    {"ZL9",  "Auckland & Campbell Is.","OC", 32, 60},
    {"3A",   "Monaco",                 "EU", 14, 27},
    {"3B6",  "Agalega & St Brandon",   "AF", 39, 53},
    {"3B7",  "St Brandon Island",      "AF", 39, 53},
    {"3B8",  "Mauritius",              "AF", 39, 53},
    {"3B9",  "Rodriguez Island",       "AF", 39, 53},
    {"3C",   "Equatorial Guinea",      "AF", 36, 47},
    {"3D2",  "Fiji",                   "OC", 28, 56},
    {"3DA",  "Swaziland",              "AF", 38, 57},
    {"3V",   "Tunisia",                "AF", 33, 37},
    {"3W",   "Vietnam",                "AS", 26, 49},
    {"3X",   "Guinea",                 "AF", 35, 46},
    {"3Y",   "Bouvet Island",          "AF", 38, 67},
    {"3Z",   "Poland",                 "EU", 15, 28},
    {"4J",   "Azerbaijan",             "AS", 21, 29},
    {"4K",   "Azerbaijan",             "AS", 21, 29},
    {"4L",   "Georgia",                "AS", 21, 29},
    {"4O",   "Montenegro",             "EU", 15, 28},
    {"4S",   "Sri Lanka",              "AS", 26, 41},
    {"4U1I", "ITU HQ Geneva",          "EU", 14, 28},
    {"4U1U", "UN HQ New York",         "NA",  5,  8},
    {"4W",   "Timor-Leste",            "OC", 28, 54},
    {"4X",   "Israel",                 "AS", 20, 39},
    {"5A",   "Libya",                  "AF", 33, 38},
    {"5B",   "Cyprus",                 "AS", 20, 39},
    {"5H",   "Tanzania",               "AF", 37, 53},
    {"5N",   "Nigeria",                "AF", 35, 46},
    {"5R",   "Madagascar",             "AF", 39, 53},
    {"5T",   "Mauritania",             "AF", 35, 46},
    {"5U",   "Niger",                  "AF", 35, 46},
    {"5V",   "Togo",                   "AF", 35, 46},
    {"5W",   "Samoa",                  "OC", 32, 62},
    {"5X",   "Uganda",                 "AF", 36, 48},
    {"5Z",   "Kenya",                  "AF", 37, 48},
    {"6W",   "Senegal",                "AF", 35, 46},
    {"6Y",   "Jamaica",                "NA",  8, 11},
    {"7O",   "Yemen",                  "AS", 21, 39},
    {"7P",   "Lesotho",                "AF", 38, 57},
    {"7Q",   "Malawi",                 "AF", 37, 53},
    {"7T",   "Algeria",                "AF", 33, 37},
    {"7X",   "Algeria",                "AF", 33, 37},
    {"7Z",   "Saudi Arabia",           "AS", 21, 39},
    {"8P",   "Barbados",               "NA",  8, 11},
    {"8Q",   "Maldives",               "AS", 26, 41},
    {"8R",   "Guyana",                 "SA",  9, 12},
    {"9A",   "Croatia",                "EU", 15, 28},
    {"9G",   "Ghana",                  "AF", 35, 46},
    {"9H",   "Malta",                  "EU", 15, 28},
    {"9I",   "Zambia",                 "AF", 37, 53},
    {"9J",   "Zambia",                 "AF", 37, 53},
    {"9K",   "Kuwait",                 "AS", 21, 39},
    {"9L",   "Sierra Leone",           "AF", 35, 46},
    {"9M2",  "West Malaysia",          "AS", 26, 54},
    {"9M6",  "East Malaysia",          "OC", 28, 54},
    {"9N",   "Nepal",                  "AS", 26, 42},
    {"9Q",   "Dem. Rep. of Congo",     "AF", 36, 52},
    {"9U",   "Burundi",                "AF", 36, 52},
    {"9V",   "Singapore",              "AS", 28, 54},
    {"9X",   "Rwanda",                 "AF", 36, 52},
    {"9Y",   "Trinidad & Tobago",      "SA",  9, 11},

    /* ── Europe ── */
    {"CT3",  "Madeira Islands",        "AF", 33, 36},
    {"CT",   "Portugal",               "EU", 14, 37},
    {"CU",   "Azores",                 "EU", 14, 36},
    {"DL",   "Germany",                "EU", 14, 28},
    {"E7",   "Bosnia & Herzegovina",   "EU", 15, 28},
    {"EA6",  "Balearic Islands",       "EU", 14, 37},
    {"EA8",  "Canary Islands",         "AF", 33, 36},
    {"EA9",  "Ceuta & Melilla",        "AF", 33, 37},
    {"EA",   "Spain",                  "EU", 14, 37},
    {"EI",   "Ireland",                "EU", 14, 27},
    {"EK",   "Armenia",                "AS", 21, 29},
    {"ER",   "Moldova",                "EU", 16, 29},
    {"ES",   "Estonia",                "EU", 15, 29},
    {"EU",   "Belarus",                "EU", 16, 29},
    {"EW",   "Belarus",                "EU", 16, 29},
    {"EX",   "Kyrgyzstan",             "AS", 17, 30},
    {"EY",   "Tajikistan",             "AS", 17, 30},
    {"EZ",   "Turkmenistan",           "AS", 17, 30},
    {"F",    "France",                 "EU", 14, 27},
    {"FG",   "Guadeloupe",             "NA",  8, 11},
    {"FH",   "Mayotte",                "AF", 39, 53},
    {"FJ",   "Saint Barthelemy",       "NA",  8, 11},
    {"FK",   "New Caledonia",          "OC", 28, 56},
    {"FM",   "Martinique",             "NA",  8, 11},
    {"FO",   "French Polynesia",       "OC", 31, 63},
    {"FP",   "St Pierre & Miquelon",   "NA",  5,  9},
    {"FR",   "Reunion Island",         "AF", 39, 53},
    {"FT5W", "Crozet Island",          "AF", 38, 68},
    {"FT5X", "Kerguelen Islands",      "AF", 68, 68},
    {"FT5Z", "Amsterdam & St Paul",    "AF", 68, 68},
    {"FW",   "Wallis & Futuna Is.",    "OC", 32, 62},
    {"FY",   "French Guiana",          "SA",  9, 12},
    {"G",    "England",                "EU", 14, 27},
    {"GD",   "Isle of Man",            "EU", 14, 27},
    {"GI",   "Northern Ireland",       "EU", 14, 27},
    {"GJ",   "Jersey",                 "EU", 14, 27},
    {"GM",   "Scotland",               "EU", 14, 27},
    {"GU",   "Guernsey",               "EU", 14, 27},
    {"GW",   "Wales",                  "EU", 14, 27},
    {"HA",   "Hungary",                "EU", 15, 28},
    {"HB",   "Switzerland",            "EU", 14, 28},
    {"HC",   "Ecuador",                "SA", 10, 12},
    {"HC8",  "Galapagos Islands",      "SA", 10, 12},
    {"HH",   "Haiti",                  "NA",  8, 11},
    {"HI",   "Dominican Republic",     "NA",  8, 11},
    {"HK",   "Colombia",               "SA",  9, 12},
    {"HK0M", "Malpelo Island",         "SA",  9, 12},
    {"HK0S", "San Andres Island",      "NA",  7, 11},
    {"HL",   "South Korea",            "AS", 25, 44},
    {"HP",   "Panama",                 "NA",  7, 11},
    {"HR",   "Honduras",               "NA",  7, 11},
    {"HS",   "Thailand",               "AS", 26, 49},
    {"HV",   "Vatican City",           "EU", 15, 28},
    {"HZ",   "Saudi Arabia",           "AS", 21, 39},
    {"I",    "Italy",                  "EU", 15, 28},
    {"IS",   "Sardinia",               "EU", 15, 28},
    {"IT9",  "Sicily",                 "EU", 15, 28},
    {"J2",   "Djibouti",               "AF", 37, 48},
    {"J3",   "Grenada",                "NA",  8, 11},
    {"J5",   "Guinea-Bissau",          "AF", 35, 46},
    {"J6",   "Saint Lucia",            "NA",  8, 11},
    {"J7",   "Dominica",               "NA",  8, 11},
    {"J8",   "Saint Vincent",          "NA",  8, 11},
    {"JA",   "Japan",                  "AS", 25, 45},
    {"JT",   "Mongolia",               "AS", 23, 32},
    {"JW",   "Svalbard",               "EU", 18, 18},
    {"JX",   "Jan Mayen",              "EU", 18, 18},
    {"JY",   "Jordan",                 "AS", 20, 39},
    {"K",    "USA",                    "NA",  5,  8},
    {"LA",   "Norway",                 "EU", 18, 18},
    {"LU",   "Argentina",              "SA", 13, 14},
    {"LX",   "Luxembourg",             "EU", 14, 28},
    {"LY",   "Lithuania",              "EU", 15, 29},
    {"LZ",   "Bulgaria",               "EU", 20, 28},
    {"N",    "USA",                    "NA",  5,  8},
    {"OA",   "Peru",                   "SA", 10, 12},
    {"OD",   "Lebanon",                "AS", 20, 39},
    {"OE",   "Austria",                "EU", 15, 28},
    {"OH",   "Finland",                "EU", 18, 18},
    {"OH0",  "Aland Islands",          "EU", 18, 18},
    {"OJ0",  "Market Reef",            "EU", 18, 18},
    {"OK",   "Czech Republic",         "EU", 15, 28},
    {"OM",   "Slovakia",               "EU", 15, 28},
    {"ON",   "Belgium",                "EU", 14, 27},
    {"OX",   "Greenland",              "NA",  40, 5},
    {"OY",   "Faroe Islands",          "EU", 14, 18},
    {"OZ",   "Denmark",                "EU", 14, 18},
    {"P2",   "Papua New Guinea",       "OC", 28, 51},
    {"P4",   "Aruba",                  "SA",  9, 11},
    {"PA",   "Netherlands",            "EU", 14, 27},
    {"PJ2",  "Curacao",                "SA",  9, 11},
    {"PJ4",  "Bonaire",                "SA",  9, 11},
    {"PJ5",  "Sint Eustatius & Saba",  "NA",  8, 11},
    {"PJ7",  "Sint Maarten",           "NA",  8, 11},
    {"PY",   "Brazil",                 "SA", 11, 15},
    {"PY0F", "Fernando de Noronha",    "SA", 11, 13},
    {"PY0S", "St Peter & St Paul",     "SA", 11, 13},
    {"PY0T", "Trindade & Martim Vaz",  "SA", 11, 15},
    {"PZ",   "Suriname",               "SA",  9, 12},
    {"R",    "Russia",                 "EU", 16, 29},
    {"RA",   "Russia",                 "EU", 16, 29},
    {"S0",   "Western Sahara",         "AF", 33, 46},
    {"S2",   "Bangladesh",             "AS", 26, 42},
    {"S5",   "Slovenia",               "EU", 15, 28},
    {"S7",   "Seychelles",             "AF", 39, 53},
    {"S9",   "Sao Tome & Principe",    "AF", 36, 47},
    {"SM",   "Sweden",                 "EU", 18, 18},
    {"SP",   "Poland",                 "EU", 15, 28},
    {"SQ",   "Poland",                 "EU", 15, 28},
    {"ST",   "Sudan",                  "AF", 34, 48},
    {"SU",   "Egypt",                  "AF", 34, 38},
    {"SV",   "Greece",                 "EU", 20, 28},
    {"SV5",  "Dodecanese",             "EU", 20, 28},
    {"SV9",  "Crete",                  "EU", 20, 28},
    {"T2",   "Tuvalu",                 "OC", 28, 65},
    {"T30",  "W. Kiribati",            "OC", 31, 65},
    {"T31",  "C. Kiribati",            "OC", 31, 62},
    {"T32",  "E. Kiribati",            "OC", 31, 61},
    {"T33",  "Banaba Island",          "OC", 28, 65},
    {"T5",   "Somalia",                "AF", 37, 48},
    {"T7",   "San Marino",             "EU", 15, 28},
    {"T8",   "Palau",                  "OC", 27, 64},
    {"T9",   "Bosnia & Herzegovina",   "EU", 15, 28},
    {"TA",   "Turkey",                 "AS", 20, 39},
    {"TF",   "Iceland",                "EU", 40, 17},
    {"TG",   "Guatemala",              "NA",  7, 11},
    {"TI",   "Costa Rica",             "NA",  7, 11},
    {"TI9",  "Cocos Island",           "NA",  7, 11},
    {"TJ",   "Cameroon",               "AF", 36, 47},
    {"TK",   "Corsica",                "EU", 15, 28},
    {"TL",   "Central African Rep.",   "AF", 36, 47},
    {"TN",   "Republic of Congo",      "AF", 36, 52},
    {"TR",   "Gabon",                  "AF", 36, 52},
    {"TT",   "Chad",                   "AF", 34, 47},
    {"TU",   "Ivory Coast",            "AF", 35, 46},
    {"TY",   "Benin",                  "AF", 35, 46},
    {"TZ",   "Mali",                   "AF", 35, 46},
    {"UA",   "Russia",                 "EU", 16, 29},
    {"UK",   "Uzbekistan",             "AS", 17, 30},
    {"UN",   "Kazakhstan",             "AS", 17, 30},
    {"UQ",   "Kazakhstan",             "AS", 17, 30},
    {"UR",   "Ukraine",                "EU", 16, 29},
    {"V2",   "Antigua & Barbuda",      "NA",  8, 11},
    {"V3",   "Belize",                 "NA",  7, 11},
    {"V4",   "St Kitts & Nevis",       "NA",  8, 11},
    {"V5",   "Namibia",                "AF", 38, 57},
    {"V6",   "Micronesia",             "OC", 27, 64},
    {"V7",   "Marshall Islands",       "OC", 31, 65},
    {"V8",   "Brunei",                 "OC", 28, 54},
    {"VE",   "Canada",                 "NA",  5,  4},
    {"VK",   "Australia",              "OC", 29, 55},
    {"VK4",  "Australia",              "OC", 30, 55},
    {"VP2E", "Anguilla",               "NA",  8, 11},
    {"VP6",  "Pitcairn Island",        "OC", 32, 63},
    {"VQ9",  "Chagos Islands",         "AF", 39, 41},
    {"VR",   "Hong Kong",              "AS", 24, 44},
    {"VS6",  "Hong Kong",              "AS", 24, 44},
    {"VU",   "India",                  "AS", 26, 41},
    {"VU4",  "Andaman & Nicobar Is.",  "AS", 26, 49},
    {"VU7",  "Lakshadweep Islands",    "AS", 26, 41},
    {"W",    "USA",                    "NA",  5,  8},
    {"XE",   "Mexico",                 "NA",  7, 10},
    {"XF4",  "Revillagigedo",          "NA",  7, 10},
    {"XT",   "Burkina Faso",           "AF", 35, 46},
    {"XU",   "Cambodia",               "AS", 26, 49},
    {"XV",   "Vietnam",                "AS", 26, 49},
    {"XW",   "Laos",                   "AS", 26, 49},
    {"XX9",  "Macao",                  "AS", 24, 44},
    {"XY",   "Myanmar",                "AS", 26, 49},
    {"XZ",   "Myanmar",                "AS", 26, 49},
    {"YA",   "Afghanistan",            "AS", 21, 40},
    {"YB",   "Indonesia",              "OC", 28, 51},
    {"YI",   "Iraq",                   "AS", 21, 39},
    {"YJ",   "Vanuatu",                "OC", 28, 56},
    {"YK",   "Syria",                  "AS", 20, 39},
    {"YL",   "Latvia",                 "EU", 15, 29},
    {"YN",   "Nicaragua",              "NA",  7, 11},
    {"YO",   "Romania",                "EU", 20, 28},
    {"YS",   "El Salvador",            "NA",  7, 11},
    {"YU",   "Serbia",                 "EU", 15, 28},
    {"YV",   "Venezuela",              "SA",  9, 12},
    {"YV0",  "Aves Island",            "NA",  8, 11},
    {"Z2",   "Zimbabwe",               "AF", 38, 53},
    {"Z3",   "North Macedonia",        "EU", 15, 28},
    {"Z6",   "Kosovo",                 "EU", 15, 28},
    {"ZA",   "Albania",                "EU", 15, 28},
    {"ZB",   "Gibraltar",              "EU", 14, 37},
    {"ZC4",  "UK Sov. Bases Cyprus",   "AS", 20, 39},
    {"ZD7",  "St Helena",              "AF", 36, 66},
    {"ZD8",  "Ascension Island",       "AF", 36, 66},
    {"ZD9",  "Tristan da Cunha",       "AF", 38, 66},
    {"ZF",   "Cayman Islands",         "NA",  8, 11},
    {"ZK2",  "Niue",                   "OC", 32, 62},
    {"ZL",   "New Zealand",            "OC", 32, 60},
    {"ZP",   "Paraguay",               "SA", 11, 14},
    {"ZS",   "South Africa",           "AF", 38, 57},
    {"ZS8",  "Prince Edward & Marion", "AF", 38, 57},

    /* ── Africa ── */
    {"5B",   "Cyprus",                 "AS", 20, 39},
    {"6V",   "Senegal",                "AF", 35, 46},
    {"7U",   "Algeria",                "AF", 33, 37},
    {"9G",   "Ghana",                  "AF", 35, 46},
    {"C3",   "Andorra",                "EU", 14, 27},
    {"C5",   "The Gambia",             "AF", 35, 46},
    {"C6",   "Bahamas",                "NA",  8, 11},
    {"C8",   "Mozambique",             "AF", 37, 53},
    {"C9",   "Mozambique",             "AF", 37, 53},
    {"CE",   "Chile",                  "SA", 12, 14},
    {"CE0A", "Easter Island",          "SA", 12, 63},
    {"CE0X", "San Felix Islands",      "SA", 12, 14},
    {"CE0Z", "Juan Fernandez Is.",     "SA", 12, 14},
    {"CE9",  "Antarctica",             "AN", 38, 67},
    {"CM",   "Cuba",                   "NA",  8, 11},
    {"CN",   "Morocco",                "AF", 33, 37},
    {"CP",   "Bolivia",                "SA", 10, 12},
    {"CS",   "Portugal",               "EU", 14, 37},
    {"CX",   "Uruguay",                "SA", 13, 14},

    /* ── Asia / Pacific ── */
    {"A2",   "Botswana",               "AF", 38, 57},
    {"A3",   "Tonga",                  "OC", 32, 62},
    {"A4",   "Oman",                   "AS", 21, 39},
    {"A5",   "Bhutan",                 "AS", 26, 42},
    {"A6",   "United Arab Emirates",   "AS", 21, 39},
    {"A7",   "Qatar",                  "AS", 21, 39},
    {"A9",   "Bahrain",                "AS", 21, 39},
    {"AP",   "Pakistan",               "AS", 21, 41},
    {"BV",   "Taiwan",                 "AS", 24, 44},
    {"BY",   "China",                  "AS", 24, 44},
    {"BG",   "China",                  "AS", 24, 44},
    {"BA",   "China",                  "AS", 24, 44},
    {"BI",   "China",                  "AS", 24, 44},
    {"BT",   "China",                  "AS", 24, 44},
    {"D2",   "Angola",                 "AF", 36, 52},
    {"D4",   "Cape Verde",             "AF", 35, 46},
    {"D6",   "Comoros",                "AF", 39, 53},
    {"DU",   "Philippines",            "OC", 27, 50},
    {"E2",   "Thailand",               "AS", 26, 49},
    {"E3",   "Eritrea",                "AF", 34, 48},
    {"E4",   "Palestinian Auth.",      "AS", 20, 39},
    {"E5",   "North Cook Islands",     "OC", 32, 62},
    {"E6",   "Niue",                   "OC", 32, 62},
    {"E9",   "Bosnia & Herzegovina",   "EU", 15, 28},
    {"EK",   "Armenia",                "AS", 21, 29},
    {"EP",   "Iran",                   "AS", 21, 40},
    {"ER",   "Moldova",                "EU", 16, 29},
    {"ET",   "Ethiopia",               "AF", 34, 48},
    {"H4",   "Solomon Islands",        "OC", 28, 51},
    {"H40",  "Temotu Province",        "OC", 28, 51},
    {"HL",   "South Korea",            "AS", 25, 44},
    {"HZ",   "Saudi Arabia",           "AS", 21, 39},

    /* ── North & Central America / Caribbean ── */
    {"CO",   "Cuba",                   "NA",  8, 11},
    {"CY0",  "Sable Island",           "NA",  5,  9},
    {"CY9",  "St Paul Island",         "NA",  5,  9},

    /* ── Pacific ── */
    {"KH",   "Hawaii (generic)",       "OC", 31, 61},
    {"KG4",  "Guantanamo Bay",         "NA",  8, 11},
    {"NH",   "Hawaii (alt)",           "OC", 31, 61},
    {"KV4",  "US Virgin Islands",      "NA",  8, 11},

    /* ── Antarctica ── */
    {"VP8",  "Antarctica",             "AN", 38, 67},
    {"RI1AN","Antarctica",             "AN", 38, 67},
    {"VK0",  "Antarctica",             "AN", 38, 67},
    {"KC4",  "Antarctica",             "AN", 38, 67},
    {"LU",   "Argentina",              "SA", 13, 14},
    {"CE9",  "Antarctica",             "AN", 38, 67},

    /* ── Catch-all sentinel ── */
    {"",     "Unknown",                "??",  0,  0}
};

/* ──────────────────────── GLOBAL STATE ─────────────────────────── */
static Config  g_cfg;
static int     g_session_qsos = 0;
static time_t  g_session_start;
static int     g_color = 1;

/* ────────────────────────── CRC-32 ─────────────────────────────── */
static uint32_t crc32_tbl[256];
static int      crc32_ready = 0;

static void crc32_init(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int j = 0; j < 8; j++)
            c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc32_tbl[i] = c;
    }
    crc32_ready = 1;
}

static uint32_t crc32(const void* data, size_t len) {
    if (!crc32_ready) crc32_init();
    uint32_t crc = 0xFFFFFFFFu;
    const uint8_t* b = (const uint8_t*)data;
    for (size_t i = 0; i < len; i++)
        crc = crc32_tbl[(crc ^ b[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

static uint32_t qso_crc(QSO* q) {
    return crc32(q, offsetof(QSO, checksum));
}

/* ─────────────────────── UTILITY FUNCTIONS ─────────────────────── */
void clearScreen(void) {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

void waitForEnter(void) {
    printf(g_color ? "\n" DIM "  Press Enter to continue..." RESET
        : "\n  Press Enter to continue...");
    getchar();
}

void toUpperCase(char* str) {
    for (int i = 0; str[i]; i++) str[i] = (char)toupper((unsigned char)str[i]);
}

void printSectionHeader(const char* title) {
    if (g_color) {
        int w = 60, len = (int)strlen(title), pad = (w - len) / 2;
        printf(BOLD CYAN "\n  +");
        for (int i = 0; i < w; i++) printf("=");
        printf("+\n  |");
        for (int i = 0; i < pad; i++) printf(" ");
        printf(BRIGHT_YEL " %s " CYAN, title);
        int rp = w - pad - len - 2; if (rp < 0) rp = 0;
        for (int i = 0; i < rp; i++) printf(" ");
        printf("|\n  +");
        for (int i = 0; i < w; i++) printf("=");
        printf("+\n" RESET);
    }
    else {
        printf("\n  === %s ===\n", title);
    }
}

void printOK(const char* m) { printf(g_color ? BRIGHT_GRN "  [OK] %s\n" RESET : "  [OK] %s\n", m); }
void printERR(const char* m) { printf(g_color ? BRIGHT_RED  "  [!!] %s\n" RESET : "  [!!] %s\n", m); }
void printWARN(const char* m) { printf(g_color ? BRIGHT_YEL  "  [??] %s\n" RESET : "  [??] %s\n", m); }
void printINFO(const char* m) { printf(g_color ? CYAN        "  [ii] %s\n" RESET : "  [ii] %s\n", m); }

const char* qsl_str(QSLStatus s) { return (s >= 0 && s <= 5) ? QSL_LABELS[s] : "?"; }

/* ─────────────────────── CONFIG ────────────────────────────────── */
void loadConfig(void) {
    strncpy(g_cfg.operator_call, OPERATOR, MAX_CALLSIGN - 1);
    strncpy(g_cfg.operator_name, "Operator", MAX_NAME - 1);
    strncpy(g_cfg.home_grid, "JN75", MAX_GRID - 1);
    g_cfg.default_power = 100;
    g_cfg.use_color = 1;
    g_cfg.auto_backup = 1;
    g_cfg.contest_mode = 0;
    g_cfg.page_size = PAGE_SIZE;

    FILE* f = fopen(CONFIG_FILE, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (line[0] == '#' || !line[0]) continue;
        char k[64], v[192];
        if (sscanf(line, "%63[^=]=%191s", k, v) != 2) continue;
        if (!strcmp(k, "call"))         strncpy(g_cfg.operator_call, k, 0), strncpy(g_cfg.operator_call, v, MAX_CALLSIGN - 1);
        else if (!strcmp(k, "name"))         strncpy(g_cfg.operator_name, v, MAX_NAME - 1);
        else if (!strcmp(k, "grid"))         strncpy(g_cfg.home_grid, v, MAX_GRID - 1);
        else if (!strcmp(k, "power"))        g_cfg.default_power = atoi(v);
        else if (!strcmp(k, "color"))        g_cfg.use_color = atoi(v);
        else if (!strcmp(k, "auto_backup"))  g_cfg.auto_backup = atoi(v);
        else if (!strcmp(k, "page_size"))    g_cfg.page_size = atoi(v);
    }
    fclose(f);
    g_color = g_cfg.use_color;
}

void saveConfig(void) {
    FILE* f = fopen(CONFIG_FILE, "w");
    if (!f) { printERR("Cannot write config."); return; }
    fprintf(f, "# HAM Logger v%s — 9A5AHN\n", VERSION);
    fprintf(f, "call=%s\nname=%s\ngrid=%s\npower=%d\ncolor=%d\nauto_backup=%d\npage_size=%d\n",
        g_cfg.operator_call, g_cfg.operator_name, g_cfg.home_grid,
        g_cfg.default_power, g_cfg.use_color, g_cfg.auto_backup, g_cfg.page_size);
    fclose(f);
    printOK("Configuration saved.");
}

/* ─────────────────────── DXCC LOOKUP ───────────────────────────── */
void lookupDXCC(const char* call, char* country, char* continent, int* cq, int* itu) {
    int best = 0;
    const DXCCEntry* match = &DXCC_TABLE[0];
    for (int i = 0; DXCC_TABLE[i].prefix[0]; i++) {
        int pl = (int)strlen(DXCC_TABLE[i].prefix);
        if (pl > best && strncasecmp(call, DXCC_TABLE[i].prefix, pl) == 0) {
            best = pl; match = &DXCC_TABLE[i];
        }
    }
    strncpy(country, match->country, MAX_COUNTRY - 1);
    strncpy(continent, match->continent, MAX_CONTINENT - 1);
    *cq = match->cq_zone; *itu = match->itu_zone;
}

/* ─────────────────── VALIDATION ────────────────────────────────── */
int validateCallsign(char* c) {
    int l = (int)strlen(c);
    if (l < 3 || l >= MAX_CALLSIGN) return 0;
    for (int i = 0; i < l; i++)
        if (!isalnum((unsigned char)c[i]) && c[i] != '/' && c[i] != '-') return 0;
    return 1;
}
int validateRST(int r) {
    int a = r / 100, b = (r / 10) % 10, c = r % 10;
    return (a >= 1 && a <= 5 && b >= 1 && b <= 9 && c >= 1 && c <= 9);
}
int validateGrid(char* g) {
    int l = (int)strlen(g);
    if (l != 4 && l != 6) return 0;
    if (!isupper((unsigned char)g[0]) || !isupper((unsigned char)g[1])) return 0;
    if (!isdigit((unsigned char)g[2]) || !isdigit((unsigned char)g[3])) return 0;
    if (l == 6 && (!isalpha((unsigned char)g[4]) || !isalpha((unsigned char)g[5]))) return 0;
    return 1;
}

void getCurrentDateTime(char* date, char* time_utc) {
    time_t t; time(&t);
    struct tm buf, * ti = ham_gmtime(&t, &buf);
    strftime(date, 11, "%Y-%m-%d", ti);
    strftime(time_utc, 6, "%H:%M", ti);
}

/* ─────────────────────── FILE OPS ──────────────────────────────── */
int getNextID(void) {
    FILE* f = fopen(FILENAME, "rb"); if (!f) return 1;
    QSO q; int mx = 0;
    while (fread(&q, sizeof(QSO), 1, f) == 1) if (q.id > mx) mx = q.id;
    fclose(f); return mx + 1;
}

void saveQSO(QSO* q) {
    q->checksum = qso_crc(q);
    FILE* f = fopen(FILENAME, "ab");
    if (!f) { printERR("Cannot open log for writing."); return; }
    fwrite(q, sizeof(QSO), 1, f); fclose(f);
    g_session_qsos++;
}

int loadQSOs(QSO** qsos) {
    FILE* f = fopen(FILENAME, "rb");
    if (!f) { *qsos = NULL; return 0; }
    fseek(f, 0, SEEK_END); long sz = ftell(f);
    int n = (int)(sz / sizeof(QSO));
    fseek(f, 0, SEEK_SET);
    if (n == 0) { fclose(f); *qsos = NULL; return 0; }
    *qsos = (QSO*)malloc((size_t)n * sizeof(QSO));
    if (!*qsos) { fclose(f); return 0; }
    fread(*qsos, sizeof(QSO), n, f); fclose(f); return n;
}

void saveAllQSOs(QSO* qsos, int n) {
    FILE* f = fopen(FILENAME, "wb");
    if (!f) { printERR("Cannot write log."); return; }
    for (int i = 0; i < n; i++) { qsos[i].checksum = qso_crc(&qsos[i]); fwrite(&qsos[i], sizeof(QSO), 1, f); }
    fclose(f);
}

/* ─────────────────────── SORT ───────────────────────────────────── */
static SortField g_sf = SORT_ID;
static int g_sa = 1;

int cmpQSO(const void* a, const void* b) {
    const QSO* qa = (const QSO*)a, * qb = (const QSO*)b;
    int c = 0;
    switch (g_sf) {
    case SORT_CALLSIGN: c = strcmp(qa->callsign, qb->callsign); break;
    case SORT_DATE:     c = strcmp(qa->date, qb->date); break;
    case SORT_BAND:     c = strcmp(qa->band, qb->band); break;
    case SORT_MODE:     c = strcmp(qa->mode, qb->mode); break;
    case SORT_COUNTRY:  c = strcmp(qa->country, qb->country); break;
    case SORT_FREQ:     c = (qa->frequency > qb->frequency) ? 1 : (qa->frequency < qb->frequency) ? -1 : 0; break;
    case SORT_RST:      c = qa->rst_received - qb->rst_received; break;
    default:            c = qa->id - qb->id; break;
    }
    return g_sa ? c : -c;
}

void sortQSOs(QSO* q, int n, SortField sf, int asc) {
    g_sf = sf; g_sa = asc; qsort(q, n, sizeof(QSO), cmpQSO);
}

/* ─────────────────────── DISPLAY ────────────────────────────────── */
void printBanner(void) {
    clearScreen();
    if (g_color) {
        printf(BOLD CYAN
            "\n  +--------------------------------------------------------------+\n"
            "  |" BRIGHT_YEL "        HAM RADIO QSO LOGGER v%-6s                      " CYAN "|\n"
            "  |" BRIGHT_GRN "             Amateur Radio Contact Log                      " CYAN "|\n"
            "  |" DIM "              Developed by " BRIGHT_MAG "9A5AHN" DIM "                            " CYAN "|\n"
            "  +--------------------------------------------------------------+\n"
            RESET, VERSION);
        /* Operator info bar */
        printf(CYAN "  | " RESET
            BOLD "%-15s" RESET "  " BRIGHT_YEL "%-15s" RESET "  Grid: " BRIGHT_CYAN "%-8s" RESET
            "                 " CYAN "|\n" RESET,
            g_cfg.operator_call, g_cfg.operator_name, g_cfg.home_grid);
        printf(CYAN "  +--------------------------------------------------------------+\n" RESET);
    }
    else {
        printf("\n  +--------------------------------------------------------------+\n");
        printf("  |        HAM RADIO QSO LOGGER v%-6s                              |\n", VERSION);
        printf("  |            Amateur Radio Contact Log                           |\n");
        printf("  |               Developed by 9A5AHN                              |\n");
        printf("  +--------------------------------------------------------------+\n");
        printf("  | %-15s  %-15s  Grid: %-8s               |\n",
            g_cfg.operator_call, g_cfg.operator_name, g_cfg.home_grid);
        printf("  +--------------------------------------------------------------+\n");
    }
}

void displayMenu(void) {
    if (g_color) {
        printf(CYAN "\n  +============== MAIN MENU ==============+\n" RESET);
        const char* items[] = {
            " 1  Add New QSO",
            " 2  View All QSOs (paginated)",
            " 3  Advanced Search & Filter",
            " 4  Edit QSO",
            " 5  Delete QSO",
            " 6  Statistics & ASCII Charts",
            " 7  QSL Card Manager",
            " 8  Contest Mode",
            " 9  Check Duplicates",
            "10  Export to ADIF 3.1.0",
            "11  Export to CSV",
            "12  Log Integrity Check (CRC-32)",
            "13  Backup Log",
            "14  Restore from Backup",
            "15  Configuration",
            "16  Session Info",
            " 0  Exit"
        };
        for (int i = 0; i < 17; i++)
            printf(CYAN "  | " BRIGHT_YEL "%s" RESET "%-*s" CYAN " |\n" RESET,
                items[i], (int)(38 - strlen(items[i])), "");
        printf(CYAN "  +=======================================+\n" RESET);
        printf(CYAN "  >> " RESET);
    }
    else {
        printf("\n=== MAIN MENU ===\n"
            " 1 Add QSO\n 2 View All\n 3 Search\n 4 Edit\n 5 Delete\n"
            " 6 Statistics\n 7 QSL Manager\n 8 Contest\n 9 Duplicates\n"
            "10 ADIF Export\n11 CSV Export\n12 Integrity Check\n"
            "13 Backup\n14 Restore\n15 Config\n16 Session\n 0 Exit\nChoice: ");
    }
}

void printQSOHeader(void) {
    if (g_color) {
        printf(BOLD BLUE
            "\n  %-5s %-12s %-11s %-6s %-7s %-6s %-11s %-8s %-4s %-14s %-7s\n" RESET,
            "ID", "Callsign", "Date", "Time", "Band", "Mode", "Freq(MHz)", "RST S/R", "Pwr", "Country", "QSL");
        printf(DIM BLUE); for (int i = 0; i < 98; i++) printf("-"); printf("\n" RESET);
    }
    else {
        printf("\n  %-5s %-12s %-11s %-6s %-7s %-6s %-11s %-8s %-4s %-14s %-7s\n",
            "ID", "Callsign", "Date", "Time", "Band", "Mode", "Freq(MHz)", "RST S/R", "Pwr", "Country", "QSL");
        for (int i = 0; i < 98; i++) printf("-");
        printf("\n");
    }
}

void printQSORow(QSO* q) {
    if (g_color) {
        const char* qc = (q->qsl_rcvd != QSL_NONE) ? BRIGHT_GRN : DIM;
        printf("  " BRIGHT_YEL "%-5d" RESET " " BOLD "%-12s" RESET " " CYAN "%-11s" RESET
            " %-6s " BRIGHT_MAG "%-7s" RESET " %-6s %-11.4f %03d/%-4d %-4dW %-14s %s%-7s" RESET "\n",
            q->id, q->callsign, q->date, q->time_utc, q->band, q->mode,
            q->frequency, q->rst_sent, q->rst_received, q->power,
            q->country, qc, qsl_str(q->qsl_rcvd));
    }
    else {
        printf("  %-5d %-12s %-11s %-6s %-7s %-6s %-11.4f %03d/%-4d %-4d %-14s %-7s\n",
            q->id, q->callsign, q->date, q->time_utc, q->band, q->mode,
            q->frequency, q->rst_sent, q->rst_received, q->power,
            q->country, qsl_str(q->qsl_rcvd));
    }
}

void printQSODetail(QSO* q) {
    printf("\n");
    if (g_color) printf(BOLD CYAN "  --- QSO #%d ---\n" RESET, q->id);
    else          printf("  --- QSO #%d ---\n", q->id);
    printf("  Callsign  : %-15s  Country   : %s (%s) CQ%d ITU%d\n",
        q->callsign, q->country, q->continent, q->cq_zone, q->itu_zone);
    printf("  Date/Time : %s %s UTC\n", q->date, q->time_utc);
    printf("  Band/Mode : %-7s / %-10s  Freq: %.4f MHz\n", q->band, q->mode, q->frequency);
    printf("  RST S/R   : %03d / %03d          Power: %d W\n", q->rst_sent, q->rst_received, q->power);
    printf("  Name      : %-20s  QTH: %s\n", q->name, q->qth);
    printf("  Grid      : %-10s  QSL Sent: %-8s  QSL Rcvd: %s\n",
        q->grid, qsl_str(q->qsl_sent), qsl_str(q->qsl_rcvd));
    if (strlen(q->propagation)) printf("  Propagat. : %s\n", q->propagation);
    if (q->is_contest) printf("  Contest   : %s  Sent: %s  Rcvd: %s\n",
        q->contest_name, q->serial_sent, q->serial_rcvd);
    if (q->is_satellite) printf("  Satellite : %s\n", q->sat_name);
    if (strlen(q->notes)) printf("  Notes     : %s\n", q->notes);
    uint32_t calc = qso_crc(q);
    if (g_color)
        printf("  CRC-32    : 0x%08X  %s\n",
            q->checksum, (q->checksum == calc) ? BRIGHT_GRN "OK" RESET : BRIGHT_RED "CORRUPT" RESET);
    else
        printf("  CRC-32    : 0x%08X  %s\n", q->checksum, (q->checksum == calc) ? "OK" : "CORRUPT");
}

/* ─────────────────────── PAGINATED VIEW ────────────────────────── */
void paginatedView(QSO* qsos, int count) {
    int ps = (g_cfg.page_size > 0) ? g_cfg.page_size : PAGE_SIZE;
    int page = 0, pages = (count + ps - 1) / ps;
    char cmd[16];
    while (1) {
        clearScreen(); printBanner();
        printf(g_color ? CYAN "  Page %d/%d  (%d QSOs total)\n" RESET
            : "  Page %d/%d  (%d QSOs total)\n", page + 1, pages, count);
        printQSOHeader();
        int s = page * ps, e = s + ps; if (e > count) e = count;
        for (int i = s; i < e; i++) printQSORow(&qsos[i]);
        printf(g_color ? CYAN "\n  [n]ext [p]rev [d <id>] detail [s]ort [q]uit >> " RESET
            : "\n  n/p/d<id>/s/q >> ");
        if (!fgets(cmd, sizeof(cmd), stdin)) break;
        cmd[strcspn(cmd, "\n")] = 0;
        if (cmd[0] == 'q' || cmd[0] == 'Q') break;
        else if ((cmd[0] == 'n' || cmd[0] == 'N') && page < pages - 1) page++;
        else if ((cmd[0] == 'p' || cmd[0] == 'P') && page > 0) page--;
        else if (cmd[0] == 'd' || cmd[0] == 'D') {
            int id = atoi(cmd + 1); if (!id && strlen(cmd) > 1) id = atoi(cmd + 2);
            for (int i = 0; i < count; i++) if (qsos[i].id == id) { printQSODetail(&qsos[i]); waitForEnter(); break; }
        }
        else if (cmd[0] == 's' || cmd[0] == 'S') {
            printf("  Sort: [1]ID [2]Call [3]Date [4]Band [5]Mode [6]Freq [7]Country >> ");
            char sc[4]; if (fgets(sc, sizeof(sc), stdin)) {
                int v = atoi(sc) - 1;
                if (v >= 0 && v < 8) { sortQSOs(qsos, count, (SortField)v, 1); page = 0; printOK("Sorted."); }
            }
        }
    }
}

/* ─────────────────────── ADD QSO ────────────────────────────────── */
void addQSO(void) {
    QSO q; char in[256];
    memset(&q, 0, sizeof(QSO));
    printSectionHeader("ADD NEW QSO");

    q.id = getNextID();
    getCurrentDateTime(q.date, q.time_utc);
    printf("  Current UTC: %s %s — use it? [Y/n]: ", q.date, q.time_utc);
    fgets(in, sizeof(in), stdin);
    if (in[0] == 'n' || in[0] == 'N') {
        printf("  Date (YYYY-MM-DD): "); fgets(q.date, sizeof(q.date), stdin); q.date[strcspn(q.date, "\n")] = 0;
        printf("  Time UTC (HH:MM): "); fgets(q.time_utc, sizeof(q.time_utc), stdin); q.time_utc[strcspn(q.time_utc, "\n")] = 0;
    }

    do {
        printf("  Callsign: "); fgets(q.callsign, sizeof(q.callsign), stdin);
        q.callsign[strcspn(q.callsign, "\n")] = 0; toUpperCase(q.callsign);
        if (!validateCallsign(q.callsign)) printWARN("Invalid callsign.");
    } while (!validateCallsign(q.callsign));

    lookupDXCC(q.callsign, q.country, q.continent, &q.cq_zone, &q.itu_zone);
    printf("  Detected: %s [%s] CQ%d ITU%d — override? (Enter=accept): ",
        q.country, q.continent, q.cq_zone, q.itu_zone);
    fgets(in, sizeof(in), stdin); in[strcspn(in, "\n")] = 0;
    if (strlen(in)) strncpy(q.country, in, MAX_COUNTRY - 1);

    printf("  Band: "); fgets(q.band, sizeof(q.band), stdin); q.band[strcspn(q.band, "\n")] = 0;
    if (!strlen(q.band)) strcpy(q.band, "20m");

    printf("  Frequency (MHz): "); fgets(in, sizeof(in), stdin);
    q.frequency = (strlen(in) > 1) ? atof(in) : 14.200;

    printf("  Mode: "); fgets(q.mode, sizeof(q.mode), stdin);
    q.mode[strcspn(q.mode, "\n")] = 0; if (!strlen(q.mode)) strcpy(q.mode, "SSB");
    toUpperCase(q.mode);

    do {
        printf("  RST Sent: "); fgets(in, sizeof(in), stdin);
        q.rst_sent = (strlen(in) > 1) ? atoi(in) : 599;
        if (!validateRST(q.rst_sent)) printWARN("Invalid RST (format: 599).");
    } while (!validateRST(q.rst_sent));

    do {
        printf("  RST Received: "); fgets(in, sizeof(in), stdin);
        q.rst_received = (strlen(in) > 1) ? atoi(in) : 599;
        if (!validateRST(q.rst_received)) printWARN("Invalid RST (format: 599).");
    } while (!validateRST(q.rst_received));

    printf("  Power (W): "); fgets(in, sizeof(in), stdin);
    q.power = (strlen(in) > 1) ? atoi(in) : g_cfg.default_power;

    printf("  Grid square [optional]: ");
    fgets(q.grid, sizeof(q.grid), stdin); q.grid[strcspn(q.grid, "\n")] = 0; toUpperCase(q.grid);
    if (strlen(q.grid) && !validateGrid(q.grid)) { printWARN("Invalid grid — cleared."); memset(q.grid, 0, sizeof(q.grid)); }

    printf("  Operator name [optional]: "); fgets(q.name, sizeof(q.name), stdin); q.name[strcspn(q.name, "\n")] = 0;
    printf("  QTH/location  [optional]: "); fgets(q.qth, sizeof(q.qth), stdin); q.qth[strcspn(q.qth, "\n")] = 0;
    printf("  Propagation [optional]: ");
    fgets(q.propagation, sizeof(q.propagation), stdin); q.propagation[strcspn(q.propagation, "\n")] = 0;
    toUpperCase(q.propagation);

    printf("  Satellite contact? [y/N]: "); fgets(in, sizeof(in), stdin);
    if (in[0] == 'y' || in[0] == 'Y') {
        q.is_satellite = 1;
        printf("  Satellite name: ");
        fgets(q.sat_name, sizeof(q.sat_name), stdin); q.sat_name[strcspn(q.sat_name, "\n")] = 0;
        toUpperCase(q.sat_name);
    }

    printf("  Contest contact? [y/N]: "); fgets(in, sizeof(in), stdin);
    if (in[0] == 'y' || in[0] == 'Y') {
        q.is_contest = 1;
        printf("  Contest name: "); fgets(q.contest_name, sizeof(q.contest_name), stdin); q.contest_name[strcspn(q.contest_name, "\n")] = 0;
        printf("  Serial sent: ");  fgets(q.serial_sent, sizeof(q.serial_sent), stdin); q.serial_sent[strcspn(q.serial_sent, "\n")] = 0;
        printf("  Serial rcvd: ");  fgets(q.serial_rcvd, sizeof(q.serial_rcvd), stdin); q.serial_rcvd[strcspn(q.serial_rcvd, "\n")] = 0;
    }

    printf("  QSL Sent (0=None 1=Bureau 2=Direct 3=eQSL 4=LoTW) [0]: ");
    fgets(in, sizeof(in), stdin); q.qsl_sent = (QSLStatus)((strlen(in) > 1) ? atoi(in) : 0);

    printf("  Notes [optional]: "); fgets(q.notes, sizeof(q.notes), stdin); q.notes[strcspn(q.notes, "\n")] = 0;

    saveQSO(&q);
    printf("\n"); printOK("QSO logged!"); printQSODetail(&q);
    waitForEnter();
}

/* ─────────────────────── VIEW ALL ──────────────────────────────── */
void viewAllQSOs(void) {
    clearScreen(); printBanner();
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    paginatedView(qsos, n); free(qsos);
}

/* ─────────────────────── ADVANCED SEARCH ───────────────────────── */
void advancedSearch(void) {
    printSectionHeader("ADVANCED SEARCH & FILTER");
    QSO* qsos; int count = loadQSOs(&qsos);
    if (!count) { printINFO("Log is empty."); waitForEnter(); return; }

    char f_call[MAX_CALLSIGN] = { 0 }, f_country[MAX_COUNTRY] = { 0 };
    char f_band[MAX_BAND] = { 0 }, f_mode[MAX_MODE] = { 0 };
    char f_from[11] = { 0 }, f_to[11] = { 0 }, f_grid[MAX_GRID] = { 0 };
    int  f_qsl = -1;
    char in[256];

    printf("  (Leave blank to skip any field)\n");

#define SEARCH_FIELD(prompt, dest, maxl, upper) \
    printf("  " prompt ": "); fgets(in,sizeof(in),stdin); in[strcspn(in,"\n")]=0; \
    strncpy(dest,in,maxl-1); if(upper) toUpperCase(dest);

    SEARCH_FIELD("Callsign (partial)", f_call, MAX_CALLSIGN, 1)
        SEARCH_FIELD("Country (partial)", f_country, MAX_COUNTRY, 0)
        SEARCH_FIELD("Band", f_band, MAX_BAND, 0)
        SEARCH_FIELD("Mode", f_mode, MAX_MODE, 1)
        SEARCH_FIELD("Date from YYYY-MM-DD", f_from, 11, 0)
        SEARCH_FIELD("Date to   YYYY-MM-DD", f_to, 11, 0)
        SEARCH_FIELD("Grid square", f_grid, MAX_GRID, 1)

        printf("  QSL rcvd (-1=any 0-4): "); fgets(in, sizeof(in), stdin);
    f_qsl = (strlen(in) > 1) ? atoi(in) : -1;

    QSO* res = (QSO*)malloc((size_t)count * sizeof(QSO)); int m = 0;
    for (int i = 0; i < count; i++) {
        QSO* q = &qsos[i];
        if (strlen(f_call) && !strstr(q->callsign, f_call))       continue;
        if (strlen(f_country) && !strstr(q->country, f_country))     continue;
        if (strlen(f_band) && strcasecmp(q->band, f_band))         continue;
        if (strlen(f_mode) && strcasecmp(q->mode, f_mode))         continue;
        if (strlen(f_from) && strcmp(q->date, f_from) < 0)          continue;
        if (strlen(f_to) && strcmp(q->date, f_to) > 0)            continue;
        if (strlen(f_grid) && !strstr(q->grid, f_grid))            continue;
        if (f_qsl >= 0 && (int)q->qsl_rcvd != f_qsl)           continue;
        res[m++] = *q;
    }
    free(qsos);
    if (!m) { printWARN("No matches."); free(res); waitForEnter(); return; }
    printf("\n"); char buf[64]; snprintf(buf, 64, "Found %d matching QSOs", m); printINFO(buf);
    paginatedView(res, m); free(res);
}

/* ─────────────────────── DELETE ────────────────────────────────── */
void deleteQSO(void) {
    printSectionHeader("DELETE QSO");
    printf("  QSO ID to delete: "); int id; scanf("%d", &id); getchar();
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    int idx = -1;
    for (int i = 0; i < n; i++) if (qsos[i].id == id) { idx = i; break; }
    if (idx < 0) { printERR("ID not found."); free(qsos); waitForEnter(); return; }
    printQSODetail(&qsos[idx]);
    printf(g_color ? BRIGHT_RED"\n  Confirm delete? [y/N]: "RESET : "\n  Confirm delete? [y/N]: ");
    char c[4]; fgets(c, sizeof(c), stdin);
    if (c[0] != 'y' && c[0] != 'Y') { printINFO("Cancelled."); free(qsos); waitForEnter(); return; }
    for (int i = idx; i < n - 1; i++) qsos[i] = qsos[i + 1];
    saveAllQSOs(qsos, n - 1); free(qsos);
    printOK("QSO deleted."); waitForEnter();
}

/* ─────────────────────── EDIT ──────────────────────────────────── */
void editQSO(void) {
    printSectionHeader("EDIT QSO");
    printf("  QSO ID to edit: "); int id; scanf("%d", &id); getchar();
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    int idx = -1;
    for (int i = 0; i < n; i++) if (qsos[i].id == id) { idx = i; break; }
    if (idx < 0) { printERR("ID not found."); free(qsos); waitForEnter(); return; }
    QSO* q = &qsos[idx];
    printQSODetail(q);
    printf("\n  (Leave blank to keep current value)\n\n");
    char in[256];

#define EDIT_F(pr, fld, maxl, upper) \
    printf("  " pr " [%s]: ", fld); fgets(in,sizeof(in),stdin); in[strcspn(in,"\n")]=0; \
    if(strlen(in)){strncpy(fld,in,maxl-1); if(upper) toUpperCase(fld);}

    EDIT_F("Callsign", q->callsign, MAX_CALLSIGN, 1)
        EDIT_F("Band", q->band, MAX_BAND, 0)
        EDIT_F("Mode", q->mode, MAX_MODE, 1)

        printf("  Freq [%.4f]: ", q->frequency); fgets(in, sizeof(in), stdin); if (strlen(in) > 1) q->frequency = atof(in);
    printf("  RST Sent [%03d]: ", q->rst_sent); fgets(in, sizeof(in), stdin); if (strlen(in) > 1) { int v = atoi(in); if (validateRST(v))q->rst_sent = v; }
    printf("  RST Rcvd [%03d]: ", q->rst_received); fgets(in, sizeof(in), stdin); if (strlen(in) > 1) { int v = atoi(in); if (validateRST(v))q->rst_received = v; }
    printf("  Power [%d W]: ", q->power); fgets(in, sizeof(in), stdin); if (strlen(in) > 1) q->power = atoi(in);

    EDIT_F("Grid", q->grid, MAX_GRID, 1)
        EDIT_F("Name", q->name, MAX_NAME, 0)
        EDIT_F("QTH", q->qth, MAX_QTH, 0)
        EDIT_F("Notes", q->notes, MAX_NOTES, 0)

        printf("  QSL Sent [%d]: ", (int)q->qsl_sent); fgets(in, sizeof(in), stdin); if (strlen(in) > 1) q->qsl_sent = (QSLStatus)atoi(in);
    printf("  QSL Rcvd [%d]: ", (int)q->qsl_rcvd); fgets(in, sizeof(in), stdin); if (strlen(in) > 1) q->qsl_rcvd = (QSLStatus)atoi(in);

    lookupDXCC(q->callsign, q->country, q->continent, &q->cq_zone, &q->itu_zone);
    saveAllQSOs(qsos, n); free(qsos);
    printOK("QSO updated."); waitForEnter();
}

/* ─────────────────────── STATISTICS ────────────────────────────── */
void drawBar(const char* label, int val, int mx, int w, const char* col) {
    int f = (mx > 0) ? (val * w / mx) : 0;
    printf(g_color ? "  %s%-8s"RESET" [" : "  %-8s [", col, label);
    for (int i = 0; i < w; i++) {
        if (i < f) printf(g_color ? BG_CYAN " " RESET : "#");
        else    printf(g_color ? DIM "." RESET : ".");
    }
    printf("] %d\n", val);
}

void displayStatistics(void) {
    clearScreen(); printBanner();
    printSectionHeader("STATISTICS & CHARTS");
    QSO* qsos; int count = loadQSOs(&qsos);
    if (!count) { printINFO("Log is empty."); waitForEnter(); return; }

    int tp = 0, qrp = 0, uc = 0;
    int ssb = 0, cw = 0, ft8 = 0, ft4 = 0, fm = 0, psk = 0, rtty = 0, wspr = 0, om = 0;
    int b160 = 0, b80 = 0, b40 = 0, b20 = 0, b17 = 0, b15 = 0, b12 = 0, b10 = 0, b6 = 0, vhf = 0, sat = 0;
    int qs0 = 0, qs1 = 0, qs2 = 0, qs3 = 0, qs4 = 0;
    int eu = 0, na = 0, sa = 0, af = 0, as = 0, oc = 0;
    char seen[2000][MAX_CALLSIGN]; int sn = 0;

    for (int i = 0; i < count; i++) {
        QSO* q = &qsos[i];
        tp += q->power; if (q->power <= 5) qrp++;
        int u = 1; for (int j = 0; j < sn; j++) if (!strcmp(seen[j], q->callsign)) { u = 0; break; }
        if (u && sn < 2000) { strcpy(seen[sn++], q->callsign); uc++; }
        if (strstr(q->mode, "SSB") || strstr(q->mode, "AM")) ssb++;
        else if (strstr(q->mode, "FT8"))  ft8++;
        else if (strstr(q->mode, "FT4"))  ft4++;
        else if (strstr(q->mode, "WSPR")) wspr++;
        else if (strstr(q->mode, "CW"))   cw++;
        else if (strstr(q->mode, "FM"))   fm++;
        else if (strstr(q->mode, "PSK"))  psk++;
        else if (strstr(q->mode, "RTTY")) rtty++;
        else om++;
        if (strstr(q->band, "160")) b160++;
        else if (strstr(q->band, "80"))  b80++;
        else if (strstr(q->band, "40"))  b40++;
        else if (strstr(q->band, "20"))  b20++;
        else if (strstr(q->band, "17"))  b17++;
        else if (strstr(q->band, "15"))  b15++;
        else if (strstr(q->band, "12"))  b12++;
        else if (strstr(q->band, "10"))  b10++;
        else if (strstr(q->band, "6m"))  b6++;
        else if (strstr(q->band, "2m") || strstr(q->band, "70cm")) vhf++;
        else if (q->is_satellite) sat++;
        switch (q->qsl_rcvd) {
        case QSL_NONE:qs0++; break; case QSL_BUREAU:qs1++; break;
        case QSL_DIRECT:qs2++; break; case QSL_EQSL:qs3++; break; case QSL_LOTW:qs4++; break; default:break;
        }
        if (!strcmp(q->continent, "EU")) eu++;
        else if (!strcmp(q->continent, "NA")) na++;
        else if (!strcmp(q->continent, "SA")) sa++;
        else if (!strcmp(q->continent, "AF")) af++;
        else if (!strcmp(q->continent, "AS")) as++;
        else if (!strcmp(q->continent, "OC")) oc++;
    }

    printf("\n  Total QSOs: " BOLD "%d" RESET "  Unique calls: %d  Avg pwr: %.1fW  QRP: %d (%.0f%%)\n\n",
        count, uc, (float)tp / count, qrp, 100.0f * qrp / count);

    int mv[] = { ssb,cw,ft8,ft4,fm,psk,rtty,wspr,om }, mm = 0;
    for (int i = 0; i < 9; i++) if (mv[i] > mm) mm = mv[i];
    if (g_color)printf(BOLD CYAN"  -- MODE BREAKDOWN --------------------------\n"RESET);
    else printf("  -- MODE BREAKDOWN --\n");
    drawBar("SSB", ssb, mm, 30, BRIGHT_GRN);
    drawBar("CW", cw, mm, 30, BRIGHT_YEL);
    drawBar("FT8", ft8, mm, 30, BRIGHT_MAG);
    drawBar("FT4", ft4, mm, 30, MAGENTA);
    drawBar("FM", fm, mm, 30, CYAN);
    drawBar("PSK", psk, mm, 30, BLUE);
    drawBar("RTTY", rtty, mm, 30, WHITE);
    drawBar("WSPR", wspr, mm, 30, DIM);
    drawBar("Other", om, mm, 30, DIM);

    int bv[] = { b160,b80,b40,b20,b17,b15,b12,b10,b6,vhf,sat }, bm = 0;
    for (int i = 0; i < 11; i++) if (bv[i] > bm) bm = bv[i];
    printf("\n");
    if (g_color) printf(BOLD CYAN"  -- BAND BREAKDOWN ---------------------------\n"RESET);
    else printf("  -- BAND BREAKDOWN --\n");
    drawBar("160m", b160, bm, 30, DIM);   drawBar("80m", b80, bm, 30, RED);
    drawBar("40m", b40, bm, 30, YELLOW); drawBar("20m", b20, bm, 30, BRIGHT_GRN);
    drawBar("17m", b17, bm, 30, GREEN); drawBar("15m", b15, bm, 30, CYAN);
    drawBar("12m", b12, bm, 30, BRIGHT_CYAN); drawBar("10m", b10, bm, 30, BRIGHT_YEL);
    drawBar("6m", b6, bm, 30, BRIGHT_MAG); drawBar("VHF+", vhf, bm, 30, MAGENTA);
    drawBar("SAT", sat, bm, 30, BRIGHT_GRN);

    int cv[] = { eu,na,sa,af,as,oc }, cm = 0;
    for (int i = 0; i < 6; i++) if (cv[i] > cm) cm = cv[i];
    printf("\n");
    if (g_color) printf(BOLD CYAN"  -- CONTINENTS --------------------------------\n"RESET);
    else printf("  -- CONTINENTS --\n");
    drawBar("EU", eu, cm, 30, BRIGHT_GRN); drawBar("NA", na, cm, 30, BRIGHT_YEL);
    drawBar("SA", sa, cm, 30, YELLOW);     drawBar("AF", af, cm, 30, RED);
    drawBar("AS", as, cm, 30, CYAN);       drawBar("OC", oc, cm, 30, MAGENTA);

    printf("\n  QSL Rcvd — None:%d  Bureau:%d  Direct:%d  eQSL:%d  LoTW:%d\n",
        qs0, qs1, qs2, qs3, qs4);
    free(qsos); waitForEnter();
}

/* ─────────────────────── QSL MANAGER ───────────────────────────── */
void qslManager(void) {
    printSectionHeader("QSL CARD MANAGER");
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    printf("  [1] Mark QSL sent\n  [2] Mark QSL received\n"
        "  [3] View pending (sent, not received)\n  [4] Bulk LoTW sent\n  >> ");
    char in[8]; fgets(in, sizeof(in), stdin); int ch = atoi(in);
    if (ch == 1 || ch == 2) {
        printf("  QSO ID: "); int id; scanf("%d", &id); getchar();
        printf("  Status (0-5): "); int st; scanf("%d", &st); getchar();
        for (int i = 0; i < n; i++) if (qsos[i].id == id) {
            if (ch == 1) qsos[i].qsl_sent = (QSLStatus)st;
            else       qsos[i].qsl_rcvd = (QSLStatus)st;
            printOK("Updated."); break;
        }
        saveAllQSOs(qsos, n);
    }
    else if (ch == 3) {
        printQSOHeader(); int f = 0;
        for (int i = 0; i < n; i++) if (qsos[i].qsl_sent != QSL_NONE && qsos[i].qsl_rcvd == QSL_NONE) { printQSORow(&qsos[i]); f++; }
        if (!f) printINFO("None pending.");
        else { char b[32]; snprintf(b, 32, "Total: %d pending", f); printINFO(b); }
        waitForEnter();
    }
    else if (ch == 4) {
        for (int i = 0; i < n; i++) qsos[i].qsl_sent = QSL_LOTW;
        saveAllQSOs(qsos, n); printOK("All marked LoTW sent."); waitForEnter();
    }
    free(qsos);
}

/* ─────────────────────── CONTEST MODE ──────────────────────────── */
void contestMode(void) {
    printSectionHeader("CONTEST MODE");
    char cname[MAX_CONTEST];
    printf("  Contest name: "); fgets(cname, sizeof(cname), stdin); cname[strcspn(cname, "\n")] = 0;
    int serial = 1;
    QSO* qsos; int n = loadQSOs(&qsos);
    for (int i = 0; i < n; i++) if (qsos[i].is_contest && !strcmp(qsos[i].contest_name, cname)) { int s = atoi(qsos[i].serial_sent); if (s >= serial)serial = s + 1; }
    if (qsos) free(qsos);
    printf("  Resuming at #%d\n\n", serial);
    char in[64];
    while (1) {
        printf(g_color ? BRIGHT_YEL"  QSO #%-4d  Call (q=quit): "RESET : "  QSO #%-4d  Call: ", serial);
        fgets(in, sizeof(in), stdin); in[strcspn(in, "\n")] = 0;
        if (in[0] == 'q' || in[0] == 'Q') break;
        if (!validateCallsign(in)) { printWARN("Bad callsign."); continue; }
        QSO q; memset(&q, 0, sizeof(QSO));
        q.id = getNextID(); getCurrentDateTime(q.date, q.time_utc);
        strncpy(q.callsign, in, MAX_CALLSIGN - 1); toUpperCase(q.callsign);
        lookupDXCC(q.callsign, q.country, q.continent, &q.cq_zone, &q.itu_zone);
        printf("  RST S/R [599/599]: "); fgets(in, sizeof(in), stdin);
        q.rst_sent = q.rst_received = 599;
        if (strlen(in) > 1) sscanf(in, "%d/%d", &q.rst_sent, &q.rst_received);
        printf("  Rcvd serial: "); fgets(q.serial_rcvd, sizeof(q.serial_rcvd), stdin); q.serial_rcvd[strcspn(q.serial_rcvd, "\n")] = 0;
        printf("  Band [20m]: "); fgets(q.band, sizeof(q.band), stdin); q.band[strcspn(q.band, "\n")] = 0; if (!strlen(q.band))strcpy(q.band, "20m");
        printf("  Mode [SSB]: "); fgets(q.mode, sizeof(q.mode), stdin); q.mode[strcspn(q.mode, "\n")] = 0; if (!strlen(q.mode))strcpy(q.mode, "SSB"); toUpperCase(q.mode);
        q.frequency = 14.200; q.power = g_cfg.default_power;
        q.is_contest = 1; strncpy(q.contest_name, cname, MAX_CONTEST - 1);
        snprintf(q.serial_sent, MAX_SERIAL, "%04d", serial);
        saveQSO(&q); printOK("Logged!");
        printf("  %s " CYAN "%s" RESET " %s %s S/N:%s\n", q.date, q.callsign, q.band, q.mode, q.serial_sent);
        serial++;
    }
    printOK("Contest session complete."); waitForEnter();
}

/* ─────────────────────── DUPLICATES ────────────────────────────── */
void checkDuplicates(void) {
    printSectionHeader("DUPLICATE DETECTION");
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    int dupes = 0;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
        if (!strcmp(qsos[i].callsign, qsos[j].callsign) &&
            !strcmp(qsos[i].band, qsos[j].band) &&
            !strcmp(qsos[i].mode, qsos[j].mode)) {
            if (!dupes) printQSOHeader();
            if (g_color)printf(BG_RED);
            printQSORow(&qsos[i]);
            if (g_color)printf(RESET);
            printQSORow(&qsos[j]); printf("\n"); dupes++;
        }
    }
    free(qsos);
    if (!dupes) printOK("No duplicates found.");
    else { char b[48]; snprintf(b, 48, "%d duplicate pair(s) found", dupes); printWARN(b); }
    waitForEnter();
}

/* ─────────────────────── INTEGRITY CHECK ───────────────────────── */
void logIntegrityCheck(void) {
    printSectionHeader("LOG INTEGRITY CHECK (CRC-32)");
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    int ok = 0, bad = 0;
    for (int i = 0; i < n; i++) {
        uint32_t calc = qso_crc(&qsos[i]);
        if (qsos[i].checksum == calc) ok++;
        else {
            bad++;
            printf(g_color ? BRIGHT_RED"  !! QSO #%d (%s) CORRUPT  stored=0x%08X  calc=0x%08X\n"RESET
                : "  !! QSO #%d (%s) CORRUPT  stored=0x%08X  calc=0x%08X\n",
                qsos[i].id, qsos[i].callsign, qsos[i].checksum, calc);
        }
    }
    free(qsos);
    printf("\n  Checked: %d  OK: %d  Corrupt: %d\n", n, ok, bad);
    if (!bad) printOK("All records intact.");
    else     printWARN("Corrupt records found — restore from backup!");
    waitForEnter();
}

/* ─────────────────────── ADIF EXPORT ───────────────────────────── */
void exportToADIF(void) {
    printSectionHeader("EXPORT TO ADIF 3.1.0");
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    char fn[128]; printf("  Filename [qso_export.adi]: ");
    fgets(fn, sizeof(fn), stdin); fn[strcspn(fn, "\n")] = 0;
    if (!strlen(fn)) strcpy(fn, "qso_export.adi");
    FILE* f = fopen(fn, "w");
    if (!f) { printERR("Cannot create file."); free(qsos); waitForEnter(); return; }
    time_t now; time(&now); struct tm tmbuf; char ts[32]; strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%SZ", ham_gmtime(&now, &tmbuf));
    fprintf(f, "ADIF export from HAM Logger v%s — 9A5AHN — %s\n", VERSION, ts);
    fprintf(f, "<ADIF_VER:5>3.1.0\n<PROGRAMID:10>HAM_LOGGER\n<PROGRAMVERSION:%zu>%s\n<EOH>\n\n", strlen(VERSION), VERSION);
    for (int i = 0; i < n; i++) {
        QSO* q = &qsos[i];
        char ad[9], at[5];
        snprintf(ad, 9, "%c%c%c%c%c%c%c%c", q->date[0], q->date[1], q->date[2], q->date[3], q->date[5], q->date[6], q->date[8], q->date[9]);
        snprintf(at, 5, "%c%c%c%c", q->time_utc[0], q->time_utc[1], q->time_utc[3], q->time_utc[4]);
        fprintf(f, "<CALL:%zu>%s <QSO_DATE:8>%s <TIME_ON:4>%s <BAND:%zu>%s <MODE:%zu>%s "
            "<RST_SENT:3>%03d <RST_RCVD:3>%03d ",
            strlen(q->callsign), q->callsign, ad, at,
            strlen(q->band), q->band, strlen(q->mode), q->mode,
            q->rst_sent, q->rst_received);
        char fs[20]; snprintf(fs, 20, "%.4f", q->frequency);
        char ps[12]; snprintf(ps, 12, "%d", q->power);
        fprintf(f, "<FREQ:%zu>%s <TX_PWR:%zu>%s ", strlen(fs), fs, strlen(ps), ps);
        if (strlen(q->name))    fprintf(f, "<NAME:%zu>%s ", strlen(q->name), q->name);
        if (strlen(q->qth))     fprintf(f, "<QTH:%zu>%s ", strlen(q->qth), q->qth);
        if (strlen(q->grid))    fprintf(f, "<GRIDSQUARE:%zu>%s ", strlen(q->grid), q->grid);
        if (strlen(q->country)) fprintf(f, "<COUNTRY:%zu>%s ", strlen(q->country), q->country);
        if (strlen(q->continent) && strcmp(q->continent, "??"))
            fprintf(f, "<CONT:%zu>%s ", strlen(q->continent), q->continent);
        if (q->cq_zone > 0)       fprintf(f, "<CQZ:2>%d ", q->cq_zone);
        if (q->itu_zone > 0)      fprintf(f, "<ITUZ:2>%d ", q->itu_zone);
        if (strlen(q->notes))   fprintf(f, "<NOTES:%zu>%s ", strlen(q->notes), q->notes);
        if (q->is_contest && strlen(q->contest_name))
            fprintf(f, "<CONTEST_ID:%zu>%s <STX:%zu>%s <SRX:%zu>%s ",
                strlen(q->contest_name), q->contest_name,
                strlen(q->serial_sent), q->serial_sent,
                strlen(q->serial_rcvd), q->serial_rcvd);
        if (q->is_satellite && strlen(q->sat_name))
            fprintf(f, "<SAT_NAME:%zu>%s <SAT_MODE:1>U ", strlen(q->sat_name), q->sat_name);
        const char* sv[] = { "","B","D","E","L","D" };
        if (q->qsl_sent > 0) fprintf(f, "<QSL_SENT:1>Y <QSL_SENT_VIA:1>%s ", sv[q->qsl_sent]);
        if (q->qsl_rcvd > 0) fprintf(f, "<QSL_RCVD:1>Y <QSL_RCVD_VIA:1>%s ", sv[q->qsl_rcvd]);
        fprintf(f, "<EOR>\n");
    }
    fclose(f); free(qsos);
    printOK("ADIF export complete."); printf("  File: %s  QSOs: %d\n", fn, n);
    waitForEnter();
}

/* ─────────────────────── CSV EXPORT ────────────────────────────── */
void exportToCSV(void) {
    printSectionHeader("EXPORT TO CSV");
    QSO* qsos; int n = loadQSOs(&qsos);
    if (!n) { printINFO("Log is empty."); waitForEnter(); return; }
    char fn[128]; printf("  Filename [qso_export.csv]: ");
    fgets(fn, sizeof(fn), stdin); fn[strcspn(fn, "\n")] = 0;
    if (!strlen(fn)) strcpy(fn, "qso_export.csv");
    FILE* f = fopen(fn, "w");
    if (!f) { printERR("Cannot create file."); free(qsos); waitForEnter(); return; }
    fprintf(f, "ID,Callsign,Date,Time_UTC,Band,Mode,Freq_MHz,RST_S,RST_R,Power_W,"
        "Name,QTH,Grid,Country,Continent,CQ_Zone,ITU_Zone,"
        "QSL_Sent,QSL_Rcvd,Contest,Contest_Name,Serial_S,Serial_R,"
        "Satellite,Sat_Name,Propagation,Notes\n");
    for (int i = 0; i < n; i++) {
        QSO* q = &qsos[i];
        fprintf(f, "%d,\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",%.4f,%d,%d,%d,"
            "\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",%d,%d,"
            "\"%s\",\"%s\",%d,\"%s\",\"%s\",\"%s\","
            "%d,\"%s\",\"%s\",\"%s\"\n",
            q->id, q->callsign, q->date, q->time_utc, q->band, q->mode,
            q->frequency, q->rst_sent, q->rst_received, q->power,
            q->name, q->qth, q->grid, q->country, q->continent,
            q->cq_zone, q->itu_zone,
            qsl_str(q->qsl_sent), qsl_str(q->qsl_rcvd),
            q->is_contest, q->contest_name, q->serial_sent, q->serial_rcvd,
            q->is_satellite, q->sat_name, q->propagation, q->notes);
    }
    fclose(f); free(qsos);
    printOK("CSV export complete."); printf("  File: %s  QSOs: %d\n", fn, n);
    waitForEnter();
}

/* ─────────────────────── BACKUP ────────────────────────────────── */
void backupLog(void) {
    FILE* src = fopen(FILENAME, "rb");
    if (!src) { printWARN("No log file to back up."); waitForEnter(); return; }
    HAM_MKDIR(BACKUP_DIR);
    time_t now; time(&now); struct tm tmbuf; char ts[32]; strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", ham_localtime(&now, &tmbuf));
    char bp[256]; snprintf(bp, sizeof(bp), "%sqso_%s.bak", BACKUP_DIR, ts);
    FILE* dst = fopen(bp, "wb");
    if (!dst) { printERR("Cannot create backup."); fclose(src); waitForEnter(); return; }
    char buf[4096]; size_t b;
    while ((b = fread(buf, 1, sizeof(buf), src)) > 0) fwrite(buf, 1, b, dst);
    fclose(src); fclose(dst);
    printf(g_color ? "  "BRIGHT_GRN"Backup: %s\n"RESET : "  Backup: %s\n", bp);
}

void backupLogMenu(void) {
    printSectionHeader("BACKUP LOG");
    backupLog(); waitForEnter();
}

/* ─────────────────────── RESTORE ───────────────────────────────── */
void restoreBackup(void) {
    printSectionHeader("RESTORE FROM BACKUP");
    printf("  Available backups:\n"); LIST_BACKUPS();
    char bp[256]; printf("\n  Enter backup path: "); fgets(bp, sizeof(bp), stdin); bp[strcspn(bp, "\n")] = 0;
    if (!strlen(bp)) { printINFO("Cancelled."); waitForEnter(); return; }
    FILE* src = fopen(bp, "rb");
    if (!src) { printERR("File not found."); waitForEnter(); return; }
    printf(g_color ? BRIGHT_RED"\n  WARNING: This will overwrite the current log!\n"RESET
        : "\n  WARNING: This will overwrite the current log!\n");
    printf("  Type YES to confirm: "); char c[16]; fgets(c, sizeof(c), stdin); c[strcspn(c, "\n")] = 0;
    if (strcmp(c, "YES")) { printINFO("Cancelled."); fclose(src); waitForEnter(); return; }
    backupLog();  /* auto-save current before overwrite */
    FILE* dst = fopen(FILENAME, "wb"); if (!dst) { printERR("Cannot write log."); fclose(src); waitForEnter(); return; }
    char buf[4096]; size_t b;
    while ((b = fread(buf, 1, sizeof(buf), src)) > 0) fwrite(buf, 1, b, dst);
    fclose(src); fclose(dst);
    printOK("Log restored."); waitForEnter();
}

/* ─────────────────────── CONFIG EDITOR ─────────────────────────── */
void configEditor(void) {
    printSectionHeader("CONFIGURATION");
    char in[256];
#define CFG_FIELD(prompt, fld, maxl, upper) \
    printf("  " prompt " [%s]: ", fld); fgets(in,sizeof(in),stdin); in[strcspn(in,"\n")]=0; \
    if(strlen(in)){strncpy(fld,in,maxl-1); if(upper) toUpperCase(fld);}
    CFG_FIELD("Operator callsign", g_cfg.operator_call, MAX_CALLSIGN, 1)
        CFG_FIELD("Operator name", g_cfg.operator_name, MAX_NAME, 0)
        CFG_FIELD("Home grid square", g_cfg.home_grid, MAX_GRID, 1)
        printf("  Default power W [%d]: ", g_cfg.default_power); fgets(in, sizeof(in), stdin); if (strlen(in) > 1) g_cfg.default_power = atoi(in);
    printf("  Color UI 1=yes  [%d]: ", g_cfg.use_color);     fgets(in, sizeof(in), stdin); if (strlen(in) > 1) { g_cfg.use_color = atoi(in); g_color = g_cfg.use_color; }
    printf("  Auto-backup 1=y [%d]: ", g_cfg.auto_backup);   fgets(in, sizeof(in), stdin); if (strlen(in) > 1) g_cfg.auto_backup = atoi(in);
    printf("  Page size       [%d]: ", g_cfg.page_size);      fgets(in, sizeof(in), stdin); if (strlen(in) > 1) g_cfg.page_size = atoi(in);
    saveConfig(); waitForEnter();
}

/* ─────────────────────── SESSION INFO ──────────────────────────── */
void viewSessionInfo(void) {
    printSectionHeader("SESSION INFO");
    time_t now; time(&now);
    double el = difftime(now, g_session_start);
    int h = (int)(el / 3600), m = (int)((el - h * 3600) / 60), s = (int)(el - h * 3600 - m * 60);
    struct tm tmbuf; char ts[32]; strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S UTC", ham_gmtime(&now, &tmbuf));
    QSO* qsos; int total = loadQSOs(&qsos); if (qsos) free(qsos);
    printf("  Operator    : " BOLD "%s" RESET " (%s)\n", g_cfg.operator_call, g_cfg.operator_name);
    printf("  Home Grid   : %s\n", g_cfg.home_grid);
    printf("  Session time: %02d:%02d:%02d\n", h, m, s);
    printf("  Session QSOs: " BRIGHT_GRN "%d\n" RESET, g_session_qsos);
    printf("  Total QSOs  : " BOLD "%d\n" RESET, total);
    printf("  Log file    : %s\n", FILENAME);
    printf("  Config      : %s\n", CONFIG_FILE);
    printf("  Current UTC : %s\n", ts);
    printf("  Software    : HAM Logger v%s — 73 de 9A5AHN\n", VERSION);
    waitForEnter();
}

/* ───────────────────────────── MAIN ─────────────────────────────── */

/* First-run setup: prompts operator to enter their details */
static void firstRunSetup(void) {
    char in[256];
    clearScreen();
    printf(BOLD CYAN
        "\n  +--------------------------------------------------------------+\n"
        "  |" BRIGHT_YEL "          HAM RADIO QSO LOGGER v%-6s                      " CYAN "|\n"
        "  |" BRIGHT_GRN "                  First-Time Setup                          " CYAN "|\n"
        "  |" DIM "               Developed by " BRIGHT_MAG "9A5AHN" DIM "                          " CYAN "|\n"
        "  +--------------------------------------------------------------+\n\n" RESET, VERSION);

    printf("  Welcome! Please enter your operator details.\n\n");

    printf("  Your callsign: ");
    fgets(in, sizeof(in), stdin); in[strcspn(in, "\n")] = 0;
    if (strlen(in)) { strncpy(g_cfg.operator_call, in, MAX_CALLSIGN - 1); toUpperCase(g_cfg.operator_call); }

    printf("  Your name    : ");
    fgets(in, sizeof(in), stdin); in[strcspn(in, "\n")] = 0;
    if (strlen(in)) strncpy(g_cfg.operator_name, in, MAX_NAME - 1);

    printf("  Your locator (e.g. JN75): ");
    fgets(in, sizeof(in), stdin); in[strcspn(in, "\n")] = 0;
    toUpperCase(in);
    if (strlen(in) && validateGrid(in)) strncpy(g_cfg.home_grid, in, MAX_GRID - 1);
    else if (strlen(in)) printf("  (Invalid grid format — you can set it later in Configuration)\n");

    printf("  Default TX power W [100]: ");
    fgets(in, sizeof(in), stdin);
    if (strlen(in) > 1) g_cfg.default_power = atoi(in);

    saveConfig();
    printf("\n");
    printOK("Setup complete — your details have been saved.");
    printf("\n  Press Enter to continue...");
    getchar();
}

int main(void) {
    g_session_start = time(NULL);
    loadConfig();
    g_color = g_cfg.use_color;

    /* First-run: if config file doesn't exist or callsign is still the default */
    {
        FILE* chk = fopen(CONFIG_FILE, "r");
        int is_first_run = (chk == NULL);
        if (chk) fclose(chk);
        if (is_first_run || !strcmp(g_cfg.operator_call, OPERATOR)) {
            firstRunSetup();
            loadConfig();
            g_color = g_cfg.use_color;
        }
    }

    printBanner();
    printf("\n");
    printf(g_color
        ? "  " BRIGHT_GRN "[OK]" RESET " Welcome, " BOLD "%s" RESET " (%s) — Grid: " BRIGHT_CYAN "%s" RESET " — 73 de 9A5AHN!\n"
        : "  [OK] Welcome, %s (%s) — Grid: %s — 73 de 9A5AHN!\n",
        g_cfg.operator_call, g_cfg.operator_name, g_cfg.home_grid);

    if (g_cfg.auto_backup) {
        FILE* chk = fopen(FILENAME, "rb");
        if (chk) { fclose(chk); backupLog(); }
    }

    int choice; char line[16];
    while (1) {
        displayMenu();
        if (!fgets(line, sizeof(line), stdin)) break;
        choice = atoi(line);
        switch (choice) {
        case  1: addQSO();            break;
        case  2: viewAllQSOs();       break;
        case  3: advancedSearch();    break;
        case  4: editQSO();           break;
        case  5: deleteQSO();         break;
        case  6: displayStatistics(); break;
        case  7: qslManager();        break;
        case  8: contestMode();       break;
        case  9: checkDuplicates();   break;
        case 10: exportToADIF();      break;
        case 11: exportToCSV();       break;
        case 12: logIntegrityCheck(); break;
        case 13: backupLogMenu();     break;
        case 14: restoreBackup();     break;
        case 15: configEditor();      break;
        case 16: viewSessionInfo();   break;
        case  0:
            printf("\n");
            printOK("73! Best regards from 9A5AHN — Exiting HAM Logger v" VERSION ".");
            printf("\n");
            return 0;
        default:
            printWARN("Invalid choice.");
            break;
        }
    }
    return 0;
}