#include "prayer/Places.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace di::prayer {
namespace {

// Approximate city centres in decimal degrees. The map and manual coordinates
// remain available for neighbourhood-level placement.
constexpr City cities[] = {
    {"Cairo", L"Egypt", {30.0444, 31.2357}, L"القاهرة مصر"},
    {"Makkah", L"Saudi Arabia", {21.3891, 39.8579}, L"Mecca مكة المكرمة"},
    {"Madinah", L"Saudi Arabia", {24.4672, 39.6111}, L"Medina المدينة المنورة"},
    {"Riyadh", L"Saudi Arabia", {24.7136, 46.6753}, L"الرياض"},
    {"Dubai", L"United Arab Emirates", {25.2048, 55.2708}, L"UAE دبي"},
    {"Alexandria", L"Egypt", {31.2001, 29.9187}, L"الإسكندرية اسكندرية"},
    {"Giza", L"Egypt", {30.0131, 31.2089}, L"الجيزة"},
    {"Mansoura", L"Egypt", {31.0409, 31.3785}, L"المنصورة"},
    {"Tanta", L"Egypt", {30.7865, 31.0004}, L"طنطا"},
    {"Zagazig", L"Egypt", {30.5877, 31.5020}, L"الزقازيق"},
    {"Damietta", L"Egypt", {31.4165, 31.8133}, L"دمياط"},
    {"Sharm El Sheikh", L"Egypt", {27.9158, 34.3299}, L"شرم الشيخ"},
    {"Port Said", L"Egypt", {31.2653, 32.3019}, L"بورسعيد"},
    {"Suez", L"Egypt", {29.9668, 32.5498}, L"السويس"},
    {"Ismailia", L"Egypt", {30.5965, 32.2715}, L"الإسماعيلية"},
    {"Faiyum", L"Egypt", {29.3084, 30.8428}, L"Fayoum الفيوم"},
    {"Minya", L"Egypt", {28.1099, 30.7503}, L"المنيا"},
    {"Asyut", L"Egypt", {27.1783, 31.1859}, L"Assiut أسيوط"},
    {"Sohag", L"Egypt", {26.5591, 31.6957}, L"سوهاج"},
    {"Luxor", L"Egypt", {25.6872, 32.6396}, L"الأقصر"},
    {"Aswan", L"Egypt", {24.0889, 32.8998}, L"أسوان"},
    {"Hurghada", L"Egypt", {27.2579, 33.8116}, L"الغردقة"},
    {"Jeddah", L"Saudi Arabia", {21.4858, 39.1925}, L"جدة"},
    {"Dammam", L"Saudi Arabia", {26.4207, 50.0888}, L"الدمام"},
    {"Taif", L"Saudi Arabia", {21.2854, 40.4158}, L"الطائف"},
    {"Abu Dhabi", L"United Arab Emirates", {24.4539, 54.3773}, L"UAE أبو ظبي"},
    {"Sharjah", L"United Arab Emirates", {25.3463, 55.4209}, L"UAE الشارقة"},
    {"Doha", L"Qatar", {25.2854, 51.5310}, L"الدوحة قطر"},
    {"Muscat", L"Oman", {23.588, 58.3829}, L"مسقط"},
    {"Kuwait City", L"Kuwait", {29.3759, 47.9774}, L"الكويت"},
    {"Manama", L"Bahrain", {26.2235, 50.5876}, L"المنامة"},
    {"Sanaa", L"Yemen", {15.3694, 44.191}, L"صنعاء"},
    {"Jerusalem", L"Levant", {31.7683, 35.2137}, L"Al Quds القدس"},
    {"Gaza", L"Palestine", {31.5017, 34.4668}, L"غزة"},
    {"Amman", L"Jordan", {31.9539, 35.9106}, L"عمان الأردن"},
    {"Beirut", L"Lebanon", {33.8938, 35.5018}, L"بيروت"},
    {"Damascus", L"Syria", {33.5138, 36.2765}, L"دمشق"},
    {"Baghdad", L"Iraq", {33.3152, 44.3661}, L"بغداد"},
    {"Erbil", L"Iraq", {36.1911, 44.0092}, L"أربيل"},
    {"Tehran", L"Iran", {35.6892, 51.389}, L"تهران"},
    {"Istanbul", L"Türkiye", {41.0082, 28.9784}, L"Turkey إسطنبول İstanbul"},
    {"Ankara", L"Türkiye", {39.9334, 32.8597}, L"Turkey"},
    {"Baku", L"Azerbaijan", {40.4093, 49.8671}},
    {"Almaty", L"Kazakhstan", {43.2389, 76.8897}},
    {"Tashkent", L"Uzbekistan", {41.2995, 69.2401}},
    {"Kabul", L"Afghanistan", {34.5553, 69.2075}},
    {"Islamabad", L"Pakistan", {33.6844, 73.0479}, L"اسلام آباد"},
    {"Lahore", L"Pakistan", {31.5204, 74.3587}, L"لاہور"},
    {"Karachi", L"Pakistan", {24.8607, 67.0011}, L"کراچی"},
    {"New Delhi", L"India", {28.6139, 77.209}},
    {"Mumbai", L"India", {19.076, 72.8777}, L"Bombay"},
    {"Hyderabad", L"India", {17.385, 78.4867}},
    {"Bengaluru", L"India", {12.9716, 77.5946}, L"Bangalore"},
    {"Kolkata", L"India", {22.5726, 88.3639}},
    {"Dhaka", L"Bangladesh", {23.8103, 90.4125}, L"ঢাকা"},
    {"Chattogram", L"Bangladesh", {22.3569, 91.7832}, L"Chittagong"},
    {"Colombo", L"Sri Lanka", {6.9271, 79.8612}},
    {"Kuala Lumpur", L"Malaysia", {3.139, 101.6869}, L"KL"},
    {"Singapore", L"Singapore", {1.3521, 103.8198}},
    {"Jakarta", L"Indonesia", {-6.2088, 106.8456}},
    {"Surabaya", L"Indonesia", {-7.2575, 112.7521}},
    {"Bandung", L"Indonesia", {-6.9175, 107.6191}},
    {"Bangkok", L"Thailand", {13.7563, 100.5018}},
    {"Beijing", L"China", {39.9042, 116.4074}},
    {"Hong Kong", L"China", {22.3193, 114.1694}},
    {"Tokyo", L"Japan", {35.6762, 139.6503}},
    {"Seoul", L"South Korea", {37.5665, 126.978}},
    {"Sydney", L"Australia", {-33.8688, 151.2093}},
    {"Melbourne", L"Australia", {-37.8136, 144.9631}},
    {"Perth", L"Australia", {-31.9505, 115.8605}},
    {"Auckland", L"New Zealand", {-36.8485, 174.7633}},
    {"Casablanca", L"Morocco", {33.5731, -7.5898}, L"الدار البيضاء"},
    {"Rabat", L"Morocco", {34.0209, -6.8416}, L"الرباط"},
    {"Marrakesh", L"Morocco", {31.6295, -7.9811}, L"Marrakech مراكش"},
    {"Algiers", L"Algeria", {36.7538, 3.0588}, L"Alger الجزائر"},
    {"Tunis", L"Tunisia", {36.8065, 10.1815}, L"تونس"},
    {"Tripoli", L"Libya", {32.8872, 13.1913}, L"طرابلس"},
    {"Khartoum", L"Sudan", {15.5007, 32.5599}, L"الخرطوم"},
    {"Mogadishu", L"Somalia", {2.0469, 45.3182}, L"مقديشو"},
    {"Addis Ababa", L"Ethiopia", {9.03, 38.74}},
    {"Nairobi", L"Kenya", {-1.2921, 36.8219}},
    {"Dar es Salaam", L"Tanzania", {-6.7924, 39.2083}},
    {"Lagos", L"Nigeria", {6.5244, 3.3792}},
    {"Abuja", L"Nigeria", {9.0765, 7.3986}},
    {"Kano", L"Nigeria", {12.0022, 8.592}},
    {"Accra", L"Ghana", {5.6037, -0.187}},
    {"Dakar", L"Senegal", {14.7167, -17.4677}},
    {"Cape Town", L"South Africa", {-33.9249, 18.4241}},
    {"Johannesburg", L"South Africa", {-26.2041, 28.0473}},
    {"London", L"United Kingdom", {51.5074, -0.1278}, L"UK England لندن"},
    {"Birmingham", L"United Kingdom", {52.4862, -1.8904}, L"UK England"},
    {"Manchester", L"United Kingdom", {53.4808, -2.2426}, L"UK England"},
    {"Bradford", L"United Kingdom", {53.796, -1.7594}, L"UK England"},
    {"Glasgow", L"United Kingdom", {55.8642, -4.2518}, L"UK Scotland"},
    {"Dublin", L"Ireland", {53.3498, -6.2603}},
    {"Paris", L"France", {48.8566, 2.3522}, L"باريس"},
    {"Marseille", L"France", {43.2965, 5.3698}},
    {"Brussels", L"Belgium", {50.8503, 4.3517}},
    {"Amsterdam", L"Netherlands", {52.3676, 4.9041}},
    {"Rotterdam", L"Netherlands", {51.9244, 4.4777}},
    {"Berlin", L"Germany", {52.52, 13.405}},
    {"Munich", L"Germany", {48.1351, 11.582}, L"München"},
    {"Frankfurt", L"Germany", {50.1109, 8.6821}},
    {"Vienna", L"Austria", {48.2082, 16.3738}},
    {"Zurich", L"Switzerland", {47.3769, 8.5417}, L"Zürich"},
    {"Stockholm", L"Sweden", {59.3293, 18.0686}},
    {"Malmo", L"Sweden", {55.605, 13.0038}, L"Malmö"},
    {"Oslo", L"Norway", {59.9139, 10.7522}},
    {"Copenhagen", L"Denmark", {55.6761, 12.5683}},
    {"Helsinki", L"Finland", {60.1699, 24.9384}},
    {"Madrid", L"Spain", {40.4168, -3.7038}},
    {"Barcelona", L"Spain", {41.3874, 2.1686}},
    {"Lisbon", L"Portugal", {38.7223, -9.1393}},
    {"Rome", L"Italy", {41.9028, 12.4964}},
    {"Milan", L"Italy", {45.4642, 9.19}},
    {"Sarajevo", L"Bosnia and Herzegovina", {43.8563, 18.4131}},
    {"Moscow", L"Russia", {55.7558, 37.6173}},
    {"New York", L"United States", {40.7128, -74.006}, L"NYC USA"},
    {"Los Angeles", L"United States", {34.0522, -118.2437}, L"LA USA"},
    {"Chicago", L"United States", {41.8781, -87.6298}, L"USA"},
    {"Houston", L"United States", {29.7604, -95.3698}, L"USA"},
    {"Dallas", L"United States", {32.7767, -96.797}, L"USA"},
    {"Dearborn", L"United States", {42.3223, -83.1763}, L"Michigan USA"},
    {"Washington DC", L"United States", {38.9072, -77.0369}, L"USA"},
    {"Seattle", L"United States", {47.6062, -122.3321}, L"USA"},
    {"San Francisco", L"United States", {37.7749, -122.4194}, L"USA"},
    {"Toronto", L"Canada", {43.6532, -79.3832}},
    {"Montreal", L"Canada", {45.5017, -73.5673}, L"Montréal"},
    {"Vancouver", L"Canada", {49.2827, -123.1207}},
    {"Ottawa", L"Canada", {45.4215, -75.6972}},
    {"Mexico City", L"Mexico", {19.4326, -99.1332}},
    {"Sao Paulo", L"Brazil", {-23.5505, -46.6333}, L"São Paulo"},
    {"Buenos Aires", L"Argentina", {-34.6037, -58.3816}}
};

std::wstring Normalize(std::wstring text) {
    // Ignore Arabic vowel marks and tatweel in typed or pasted place names.
    std::erase_if(text, [](wchar_t ch) {
        return (ch >= 0x064B && ch <= 0x065F) || ch == 0x0640 || ch == 0x0670;
    });
    for (auto& ch : text) {
        if (ch >= L'A' && ch <= L'Z') ch = static_cast<wchar_t>(ch + (L'a' - L'A'));
        if (ch == L'إ' || ch == L'أ' || ch == L'آ') ch = L'ا';
        if (ch == L'İ' || ch == L'ı') ch = L'i';
        if (ch == L'Ü' || ch == L'ü') ch = L'u';
        if (ch == L'Ö' || ch == L'ö') ch = L'o';
        if (ch == L'Ã' || ch == L'ã') ch = L'a';
        if (ch == L'É' || ch == L'é') ch = L'e';
    }
    const auto first = text.find_first_not_of(L" \t");
    if (first == std::wstring::npos) return {};
    return text.substr(first, text.find_last_not_of(L" \t") - first + 1);
}

}  // namespace

std::wstring City::Name() const {
    const std::string value(name);
    return {value.begin(), value.end()};
}

const City* CityAt(Coordinates place) {
    for (const auto& city : cities) {
        // A + and - step can leave a few bits of floating point roundoff.
        if (std::abs(city.point.latitude - place.latitude) < 1e-9 &&
            std::abs(city.point.longitude - place.longitude) < 1e-9) return &city;
    }
    return nullptr;
}

void RememberCity(RecentPlaces& recent, const City& city) {
    const auto it = std::find(recent.begin(), recent.end(), city.name);
    std::rotate(recent.begin(), it == recent.end() ? recent.end() - 1 : it,
                it == recent.end() ? recent.end() : it + 1);
    recent.front() = city.name;
}

std::vector<const City*> FindCities(const std::wstring& query, const RecentPlaces& recent) {
    const auto needle = Normalize(query);
    std::vector<const City*> result, aliases, prefixes, other;
    if (needle.empty()) {
        for (const auto& name : recent) {
            for (const auto& city : cities) {
                if (name == city.name && std::find(result.begin(), result.end(), &city) == result.end())
                    result.push_back(&city);
            }
        }
    }
    for (const auto& city : cities) {
        const auto name = Normalize(city.Name());
        if (needle.empty()) {
            if (std::find(recent.begin(), recent.end(), city.name) == recent.end())
                result.push_back(&city);
        } else if (name == needle) {
            result.push_back(&city);
        } else if ((L" " + Normalize(city.aliases) + L" ").find(L" " + needle + L" ") != std::wstring::npos) {
            aliases.push_back(&city);
        } else if (name.starts_with(needle)) {
            prefixes.push_back(&city);
        } else if (Normalize(name + L" " + city.country + L" " + city.aliases).find(needle) != std::wstring::npos) {
            other.push_back(&city);
        }
    }
    result.insert(result.end(), aliases.begin(), aliases.end());
    result.insert(result.end(), prefixes.begin(), prefixes.end());
    result.insert(result.end(), other.begin(), other.end());
    return result;
}

Direction Qibla(Coordinates place) {
    constexpr double rad = std::numbers::pi / 180.0;
    const double from = place.latitude * rad;
    const double to = 21.4225 * rad;
    const double delta = (39.8262 - place.longitude) * rad;
    const double y = std::sin(delta) * std::cos(to);
    const double x = std::cos(from) * std::sin(to) - std::sin(from) * std::cos(to) * std::cos(delta);
    const double dot = std::sin(from) * std::sin(to) + std::cos(from) * std::cos(to) * std::cos(delta);
    const double tangent = std::hypot(x, y);
    Direction result{6371.0088 * std::atan2(tangent, dot), std::nullopt};
    if (tangent > 1e-10 && std::abs(place.latitude) < 90.0)
        result.degrees = std::fmod(std::atan2(y, x) / rad + 360.0, 360.0);
    return result;
}

}  // namespace di::prayer
