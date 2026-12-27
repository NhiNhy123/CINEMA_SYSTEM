#include "../../include/UI/CinemaUIApp.h"
#include "../../include/UI/CinemaUIApp_ShowtimeHelpers.h"
#include "../../include/ActivityLog.h"
#include "../../include/DateFormat.h"
#include <sqlite3.h>
#include <fstream>
#include <algorithm>
#include <ctime>
#include <set>
#include <cmath>

namespace UI {

static std::map<std::string, std::string> s_genreCache;
static std::map<std::string, std::string> s_movieTitleCache;
static std::map<std::string, int> s_movieDurCache;
static std::map<std::string, std::string> s_roomNameCache;
static std::map<std::string, int> s_roomSeatCache;

static bool validateShowtimeInput(
    const std::string& inputDateStr,
    const std::string& inputTimeStr,
    const std::string& roomId,
    const std::string& movieId,
    int movieDur,
    const std::string& ignoreCode,
    const std::vector<Showtime>& stList,
    const std::vector<Movie>& mList,
    const std::vector<Room>& rList,
    std::string& errMessage,
    std::string& outStartFmt,
    std::string& outEndFmt
) {
    if (inputDateStr.empty()) {
        errMessage = "Vui lòng tự nhập ngày chiếu theo định dạng DD/MM/YYYY (ví dụ: 25/11/2026)!";
        return false;
    }
    int dDay = 0, dMon = 0, dYear = 0;
    if (!DateFormat::parseDate(inputDateStr, dDay, dMon, dYear)) {
        errMessage = "Định dạng ngày không hợp lệ! Vui lòng nhập định dạng DD/MM/YYYY (ví dụ: 15/11/2026).";
        return false;
    }
    if (dDay < 1 || dDay > 31 || dMon < 1 || dMon > 12 || dYear < 2020 || dYear > 2100) {
        errMessage = "Ngày chiếu không hợp lệ! Vui lòng kiểm tra lại ngày, tháng, năm.";
        return false;
    }

    // 1. Check if date is in the past
    std::time_t now = std::time(nullptr);
    std::tm* lt = std::localtime(&now);
    int curDay = lt->tm_mday;
    int curMon = lt->tm_mon + 1;
    int curYear = lt->tm_year + 1900;
    int curHour = lt->tm_hour;
    int curMin = lt->tm_min;

    int curDateKey = curYear * 10000 + curMon * 100 + curDay;
    int targetDateKey = dYear * 10000 + dMon * 100 + dDay;

    if (targetDateKey < curDateKey) {
        char todayBuf[32];
        snprintf(todayBuf, sizeof(todayBuf), "%02d/%02d/%04d", curDay, curMon, curYear);
        errMessage = "Không thể xếp lịch cho ngày trong quá khứ (" + inputDateStr + ")!\nNgày hiện tại là " + todayBuf + ". Vui lòng chọn từ hôm nay trở đi.";
        return false;
    }

    // 2. Check movie release period [ngayKhoiChieu, ngayKetThuc]
    for (const auto& m : mList) {
        if (m.getMaPhim() == movieId) {
            int kcD = 0, kcM = 0, kcY = 0;
            int ktD = 0, ktM = 0, ktY = 0;
            bool hasKc = DateFormat::parseDate(m.getNgayKhoiChieu(), kcD, kcM, kcY);
            bool hasKt = DateFormat::parseDate(m.getNgayKetThuc(), ktD, ktM, ktY);
            int kcKey = hasKc ? (kcY * 10000 + kcM * 100 + kcD) : 0;
            int ktKey = hasKt ? (ktY * 10000 + ktM * 100 + ktD) : 0;

            if (kcKey > 0 && targetDateKey < kcKey) {
                errMessage = "Chưa đến ngày khởi chiếu của phim '" + m.getTenPhim() + "' (" + m.getNgayKhoiChieu() + ")!\nKhông thể xếp lịch chiếu trước ngày công chiếu.";
                return false;
            }
            if (ktKey > 0 && targetDateKey > ktKey) {
                errMessage = "Đã vượt quá thời hạn công chiếu của phim '" + m.getTenPhim() + "' (" + m.getNgayKetThuc() + ")!\nPhim đã kết thúc đợt chiếu tại rạp, không thể xếp thêm suất chiếu.";
                return false;
            }
            break;
        }
    }

    // 3. Check room maintenance status
    for (const auto& r : rList) {
        if (r.getMaPhong() == roomId) {
            if (r.getTrangThaiPhong() == "TamNgung") {
                errMessage = "Phòng chiếu " + r.getTenPhong() + " (" + roomId + ") đang ở trạng thái TẠM NGƯNG BẢO TRÌ!\nVui lòng chọn phòng chiếu khác hoặc kích hoạt lại phòng.";
                return false;
            }
            break;
        }
    }

    // 4. Parse start time
    int sMins = 0;
    if (!stParseTimeToMinutes(inputTimeStr, sMins)) {
        errMessage = "Định dạng giờ bắt đầu không hợp lệ! Vui lòng nhập dạng HH:MM (ví dụ: 09:30 AM hoặc 14:00).";
        return false;
    }

    // 5. Check if start time has already passed for today
    int curMins = curHour * 60 + curMin;
    if (targetDateKey == curDateKey && sMins <= curMins) {
        char curTimeBuf[16];
        snprintf(curTimeBuf, sizeof(curTimeBuf), "%02d:%02d", curHour, curMin);
        errMessage = "Giờ bắt đầu (" + stFormatHHMM(sMins) + ") đã qua thời gian hiện tại (" + curTimeBuf + ")!\nKhông thể xếp lịch cho khung giờ đã qua.";
        return false;
    }

    int eMins = sMins + movieDur;
    outStartFmt = stFormatHHMM(sMins);
    outEndFmt = stFormatHHMM(eMins);

    long long targetAbsDays = 0;
    if (!stDateToAbsDays(inputDateStr, targetAbsDays)) {
        errMessage = "Định dạng ngày không hợp lệ!";
        return false;
    }
    long long newAbsStart = targetAbsDays * 1440LL + sMins;
    int cleaningBuf = 15; // Buffer vệ sinh phòng chiếu tối thiểu 15 phút giữa các ca
    long long newAbsEnd   = targetAbsDays * 1440LL + eMins + cleaningBuf;

    // Check independent showtime data directly from SQLite
    std::vector<Showtime> liveStList = stList;
    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK) {
        sqlite3_stmt* stmt = nullptr;
        std::string q = "SELECT maSuatChieu, maPhim, maPhong, ngayChieu, gioBatDau, gioKetThuc, giaVeCoBan FROM showtimes WHERE maPhong = '" + roomId + "';";
        if (sqlite3_prepare_v2(dbConn, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            std::vector<Showtime> dbSt;
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* c0 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                const char* c1 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                const char* c2 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                const char* c3 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
                const char* c4 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
                const char* c5 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
                double c6 = sqlite3_column_double(stmt, 6);
                dbSt.push_back(Showtime(c0 ? c0 : "", c1 ? c1 : "", c2 ? c2 : "", c3 ? c3 : "", c4 ? c4 : "", c5 ? c5 : "", c6));
            }
            sqlite3_finalize(stmt);
            if (!dbSt.empty()) liveStList = dbSt;
        }
        sqlite3_close(dbConn);
    }

    // 6. Check overlapping showtime in same room (supports any date format and cross-midnight showtimes)
    for (const auto& s : liveStList) {
        if (!ignoreCode.empty() && s.getMaSuatChieu() == ignoreCode) continue;
        if (s.getMaPhong() != roomId) continue;

        long long exAbsDays = 0;
        if (!stDateToAbsDays(s.getNgayChieu(), exAbsDays)) continue;
        if (std::llabs(exAbsDays - targetAbsDays) > 1) continue;

        int exStart = 0;
        if (!stParseTimeToMinutes(s.getGioBatDau(), exStart)) continue;
        int exDur = 120;
        for (const auto& m : mList) {
            if (m.getMaPhim() == s.getMaPhim()) { exDur = m.getThoiLuong(); break; }
        }
        int exEnd = exStart + exDur;
        stParseEndMinutesRelativeToStart(s.getGioKetThuc(), exStart, exDur, exEnd);

        long long exAbsStart = exAbsDays * 1440LL + exStart;
        long long exAbsEnd   = exAbsDays * 1440LL + exEnd + cleaningBuf;

        // Overlap condition in absolute timeline including buffer cleaning time
        if (newAbsStart < exAbsEnd && newAbsEnd > exAbsStart) {
            std::string pName = s.getMaPhim();
            for (const auto& m : mList) {
                if (m.getMaPhim() == s.getMaPhim()) { pName = m.getTenPhim(); break; }
            }
            std::string exEndDisp = s.getGioKetThuc().empty() ? stFormatHHMM(exEnd) : s.getGioKetThuc();
            errMessage = "Trùng lịch chiếu hoặc vi phạm thời gian dọn phòng (buffer " + std::to_string(cleaningBuf) + " phút)!\nPhòng " + roomId + " vào ngày " + DateFormat::normalizeDate(s.getNgayChieu()) +
                         " đã có suất chiếu " + s.getMaSuatChieu() + " (phim '" + pName + "') từ " +
                         s.getGioBatDau() + " đến " + exEndDisp + ".\n\nVui lòng chọn khung giờ khác hoặc phòng khác!";
            return false;
        }
    }

    return true;
}

static int stDaysInMonth(int month, int year) {
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 30;
    if (month == 2) {
        bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    return days[month - 1];
}

void CinemaUIApp::openStTimelineCalendar() {
    if (stTimelineCalOpen) {
        stTimelineCalOpen = false;
        return;
    }
    if (showtimeTimelineDate.empty()) showtimeTimelineDate = stTodayStr();
    if (!stDateFilterVal.empty()) showtimeTimelineDate = stDateFilterVal;
    int d = 0, m = 0, y = 0;
    if (!DateFormat::parseDate(showtimeTimelineDate, d, m, y)) {
        std::time_t now = std::time(nullptr);
        std::tm* lt = std::localtime(&now);
        m = lt ? (lt->tm_mon + 1) : 12;
        y = lt ? (lt->tm_year + 1900) : 2026;
    }
    stTimelineCalMonth = m;
    stTimelineCalYear = y;
    stTimelineCalOpen = true;
}

bool CinemaUIApp::handleStTimelineCalendarClick(sf::Vector2f mousePos) {
    if (!stTimelineCalOpen || showtimeSubTab != 1) return false;

    float leftColX = sidebarWidth + 24.f;
    float leftColW = 880.f;
    float dtBtnX = leftColX + leftColW - 176.f;
    float dtBtnY = ST_CARD_Y + 10.f;
    if (mousePos.x >= dtBtnX && mousePos.x <= dtBtnX + 156.f &&
        mousePos.y >= dtBtnY && mousePos.y <= dtBtnY + 28.f) {
        stTimelineCalOpen = false;
        return true;
    }

    float popW = 292.f;
    float popH = 304.f;
    float popX = leftColX + leftColW - 20.f - popW;
    float popY = ST_CARD_Y + 42.f;

    if (mousePos.x < popX || mousePos.x > popX + popW ||
        mousePos.y < popY || mousePos.y > popY + popH) {
        stTimelineCalOpen = false;
        return true;
    }

    // Prev month '<'
    if (mousePos.x >= popX + 12.f && mousePos.x <= popX + 42.f &&
        mousePos.y >= popY + 12.f && mousePos.y <= popY + 40.f) {
        stTimelineCalMonth--;
        if (stTimelineCalMonth < 1) { stTimelineCalMonth = 12; stTimelineCalYear--; }
        return true;
    }
    // Next month '>'
    if (mousePos.x >= popX + popW - 42.f && mousePos.x <= popX + popW - 12.f &&
        mousePos.y >= popY + 12.f && mousePos.y <= popY + 40.f) {
        stTimelineCalMonth++;
        if (stTimelineCalMonth > 12) { stTimelineCalMonth = 1; stTimelineCalYear++; }
        return true;
    }

    // Day cells
    std::tm firstDay{};
    firstDay.tm_year = stTimelineCalYear - 1900;
    firstDay.tm_mon = stTimelineCalMonth - 1;
    firstDay.tm_mday = 1;
    firstDay.tm_hour = 12;
    std::mktime(&firstDay);
    int mondayOffset = (firstDay.tm_wday + 6) % 7;
    int totalDays = stDaysInMonth(stTimelineCalMonth, stTimelineCalYear);

    float gridX = popX + 12.f;
    float gridY = popY + 78.f;
    float cellW = 38.f;
    float cellH = 30.f;

    for (int d = 1; d <= totalDays; ++d) {
        int slot = mondayOffset + (d - 1);
        int col = slot % 7;
        int row = slot / 7;
        float cx = gridX + static_cast<float>(col) * cellW;
        float cy = gridY + static_cast<float>(row) * cellH;
        if (mousePos.x >= cx && mousePos.x <= cx + cellW - 2.f &&
            mousePos.y >= cy && mousePos.y <= cy + cellH - 2.f) {
            char buf[32];
            snprintf(buf, sizeof(buf), "%02d/%02d/%04d", d, stTimelineCalMonth, stTimelineCalYear);
            stDateFilterVal = "";
            if (stDateDropdown) stDateDropdown->setSelectedIndex(0);
            showtimeTimelineDate = buf;
            stTimelineCalOpen = false;
            return true;
        }
    }

    // Footer: "Hôm nay" button
    float footY = popY + popH - 38.f;
    if (mousePos.x >= popX + 14.f && mousePos.x <= popX + 110.f &&
        mousePos.y >= footY && mousePos.y <= footY + 28.f) {
        stDateFilterVal = "";
        if (stDateDropdown) stDateDropdown->setSelectedIndex(0);
        showtimeTimelineDate = stTodayStr();
        stTimelineCalOpen = false;
        return true;
    }
    // Footer: "Đóng" button
    if (mousePos.x >= popX + popW - 86.f && mousePos.x <= popX + popW - 14.f &&
        mousePos.y >= footY && mousePos.y <= footY + 28.f) {
        stTimelineCalOpen = false;
        return true;
    }

    return true;
}

void CinemaUIApp::refreshFormMovieDropdownForDate() {
    if (!stMovieDropdown) return;

    // Preserve currently selected movie ID across date changes
    std::string prevMovieId;
    int prevDropSel = stMovieDropdown->getSelectedIndex();
    if (prevDropSel >= 0 && prevDropSel < static_cast<int>(stFilteredMovieIndices.size())) {
        int mIdx = stFilteredMovieIndices[prevDropSel];
        if (mIdx >= 0 && mIdx < static_cast<int>(movieList.size())) {
            prevMovieId = movieList[mIdx].getMaPhim();
        }
    }
    if (prevMovieId.empty() && selectedShowtimeRowIdx >= 0 && selectedShowtimeRowIdx < static_cast<int>(showtimeList.size())) {
        prevMovieId = showtimeList[selectedShowtimeRowIdx].getMaPhim();
    }
    if (prevMovieId.empty() && stFormMovieIdx >= 0 && stFormMovieIdx < static_cast<int>(movieList.size())) {
        prevMovieId = movieList[stFormMovieIdx].getMaPhim();
    }

    stFilteredMovieIndices.clear();

    std::string curDateStr = inputStDate ? inputStDate->getText() : "";
    int dDay = 0, dMon = 0, dYear = 0;
    bool validDate = DateFormat::parseDate(curDateStr, dDay, dMon, dYear);
    int targetDateKey = validDate ? (dYear * 10000 + dMon * 100 + dDay) : 0;

    // Identify movie assigned to the currently selected existing showtime (if editing/viewing one)
    std::string assignedShowtimeMovieId;
    if (selectedShowtimeRowIdx >= 0 && selectedShowtimeRowIdx < static_cast<int>(showtimeList.size())) {
        assignedShowtimeMovieId = showtimeList[selectedShowtimeRowIdx].getMaPhim();
    }

    // Current local date key (YYYYMMDD) via DateFormat
    int todayKey = 0;
    DateFormat::todayDateKey(todayKey);

    std::vector<std::string> opts;
    for (size_t i = 0; i < movieList.size(); ++i) {
        const auto& m = movieList[i];
        int kcD = 0, kcM = 0, kcY = 0;
        int ktD = 0, ktM = 0, ktY = 0;
        bool hasKc = DateFormat::parseDate(m.getNgayKhoiChieu(), kcD, kcM, kcY);
        bool hasKt = DateFormat::parseDate(m.getNgayKetThuc(), ktD, ktM, ktY);
        int kcKey = hasKc ? (kcY * 10000 + kcM * 100 + kcD) : 0;
        int ktKey = hasKt ? (ktY * 10000 + ktM * 100 + ktD) : 0;

        bool isAssignedExistingMovie = (!assignedShowtimeMovieId.empty() && m.getMaPhim() == assignedShowtimeMovieId);
        // Expired strictly when end date < today (end date == today is still valid/active)
        bool isExpired = (ktKey > 0 && todayKey > 0 && ktKey < todayKey);

        bool withinWindow = !isExpired;
        if (withinWindow && validDate) {
            if (kcKey > 0 && targetDateKey < kcKey) withinWindow = false;
            if (ktKey > 0 && targetDateKey > ktKey) withinWindow = false;
        }

        if (withinWindow || isAssignedExistingMovie) {
            stFilteredMovieIndices.push_back(static_cast<int>(i));
            std::string opt = m.getTenPhim() + " (" + std::to_string(m.getThoiLuong()) + " phút)";
            if (hasKc && hasKt) {
                opt += " [" + m.getNgayKhoiChieu().substr(0, 5) + " - " + m.getNgayKetThuc().substr(0, 5) + "]";
            }
            opts.push_back(opt);
        }
    }

    if (opts.empty()) {
        opts.push_back(validDate ? ("Không có phim công chiếu vào " + curDateStr) : "Không có phim đang chiếu");
        stMovieDropdown->setOptions(opts, 0);
        stFormMovieIdx = -1;
    } else if (prevMovieId.empty()) {
        stMovieDropdown->setOptions(opts, 0);
        stMovieDropdown->setSelectedIndex(-1);
        stFormMovieIdx = -1;
    } else {
        int newDropSel = -1;
        for (size_t fi = 0; fi < stFilteredMovieIndices.size(); ++fi) {
            int mIdx = stFilteredMovieIndices[fi];
            if (mIdx >= 0 && mIdx < static_cast<int>(movieList.size()) &&
                movieList[mIdx].getMaPhim() == prevMovieId) {
                newDropSel = static_cast<int>(fi);
                break;
            }
        }
        if (newDropSel >= 0) {
            stMovieDropdown->setOptions(opts, newDropSel);
            stFormMovieIdx = stFilteredMovieIndices[newDropSel];
        } else {
            stMovieDropdown->setOptions(opts, 0);
            stMovieDropdown->setSelectedIndex(-1);
            stFormMovieIdx = -1;
        }
    }
}

void CinemaUIApp::syncShowtimeSelectionToForm(int idx) {
    if (idx < 0 || idx >= static_cast<int>(showtimeList.size())) return;
    selectedShowtimeRowIdx = idx;
    const Showtime& st = showtimeList[idx];

    for (size_t r = 0; r < roomList.size(); ++r) {
        if (roomList[r].getMaPhong() == st.getMaPhong()) {
            stFormRoomIdx = static_cast<int>(r);
            break;
        }
    }

    if (stRoomFormDropdown) stRoomFormDropdown->setSelectedIndex(stFormRoomIdx);
    if (inputStDate) inputStDate->setText(DateFormat::normalizeDate(st.getNgayChieu()));
    refreshFormMovieDropdownForDate();

    // Map st.getMaPhim() to filtered dropdown index and sync stFormMovieIdx
    int mappedDropIdx = 0;
    for (size_t fi = 0; fi < stFilteredMovieIndices.size(); ++fi) {
        int mIdx = stFilteredMovieIndices[fi];
        if (mIdx >= 0 && mIdx < static_cast<int>(movieList.size()) && movieList[mIdx].getMaPhim() == st.getMaPhim()) {
            mappedDropIdx = static_cast<int>(fi);
            break;
        }
    }
    if (stMovieDropdown) stMovieDropdown->setSelectedIndex(mappedDropIdx);
    if (!stFilteredMovieIndices.empty() && mappedDropIdx >= 0 && mappedDropIdx < static_cast<int>(stFilteredMovieIndices.size())) {
        stFormMovieIdx = stFilteredMovieIndices[mappedDropIdx];
    } else {
        for (size_t mi = 0; mi < movieList.size(); ++mi) {
            if (movieList[mi].getMaPhim() == st.getMaPhim()) {
                stFormMovieIdx = static_cast<int>(mi);
                break;
            }
        }
    }

    if (inputStTime) {
        std::string startT = st.getGioBatDau();
        int h = 9, m = 0;
        if (sscanf(startT.c_str(), "%d:%d", &h, &m) >= 1) {
            char tb[16];
            snprintf(tb, sizeof(tb), "%02d:%02d %s", (h >= 12 ? (h > 12 ? h - 12 : 12) : (h == 0 ? 12 : h)), m, (h >= 12 ? "PM" : "AM"));
            inputStTime->setText(tb);
            stLastValidMinutes = h * 60 + m;
        } else {
            inputStTime->setText(startT);
        }
    }
}

void CinemaUIApp::refreshShowtimesDropdowns() {
    s_genreCache.clear();
    s_movieTitleCache.clear();
    s_movieDurCache.clear();
    for (const auto& m : movieList) {
        s_genreCache[m.getMaPhim()] = db.layTheLoaiCuaPhim(m.getMaPhim());
        s_movieTitleCache[m.getMaPhim()] = m.getTenPhim();
        s_movieDurCache[m.getMaPhim()] = m.getThoiLuong();
    }
    s_roomNameCache.clear();
    s_roomSeatCache.clear();
    for (const auto& r : roomList) {
        s_roomNameCache[r.getMaPhong()] = r.getTenPhong() + " - " + r.getLoaiPhong();
        s_roomSeatCache[r.getMaPhong()] = r.getSucChua();
    }

    if (stMovieFilterDropdown) {
        int curSel = stMovieFilterDropdown->getSelectedIndex();
        std::vector<std::string> movieFilterOpts = {"Tất cả các phim"};
        for (const auto& m : movieList) {
            movieFilterOpts.push_back(m.getMaPhim() + " - " + m.getTenPhim());
        }
        stMovieFilterDropdown->setOptions(movieFilterOpts, curSel);
    }
    refreshFormMovieDropdownForDate();
    if (stDateDropdown) {
        int curSel = stDateDropdown->getSelectedIndex();
        std::string today = stTodayStr();
        std::vector<std::string> dateOpts = {"Tất cả các ngày", "Hôm nay (" + today + ")"};
        for (const auto& s : showtimeList) {
            std::string d = s.getNgayChieu();
            if (d != today && std::find(dateOpts.begin(), dateOpts.end(), d) == dateOpts.end()) {
                dateOpts.push_back(d);
            }
        }
        stDateDropdown->setOptions(dateOpts, curSel);
    }
    if (stRoomDropdown) {
        int curSel = stRoomDropdown->getSelectedIndex();
        std::vector<std::string> roomOpts = {"Tất cả các phòng"};
        for (const auto& r : roomList) {
            roomOpts.push_back(r.getMaPhong() + " - " + r.getTenPhong());
        }
        stRoomDropdown->setOptions(roomOpts, curSel);
    }
    if (stRoomFormDropdown) {
        int curSel = stRoomFormDropdown->getSelectedIndex();
        std::vector<std::string> roomFormOpts;
        for (const auto& r : roomList) {
            roomFormOpts.push_back(r.getTenPhong() + " - " + r.getLoaiPhong() + " (" + std::to_string(r.getSucChua()) + " ghế)");
        }
        if (roomFormOpts.empty()) roomFormOpts.push_back("Chưa có phòng");
        stRoomFormDropdown->setOptions(roomFormOpts, curSel >= 0 ? curSel : 0);
        if (curSel < 0) stRoomFormDropdown->setSelectedIndex(-1);
    }
}


void CinemaUIApp::setupShowtimesView() {
    float leftColX = sidebarWidth + 24.f;  // 284.f
    float leftColW = 880.f;
    float rightColX = leftColX + leftColW + 20.f; // 1184.f
    float rightColW = 520.f;

    // Header Action Buttons (inside Title Card at y = 54.f)
    btnStExport = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Xuất Báo Cáo (Excel / PDF)",
        sf::Vector2f(rightColX + rightColW - 360.f, 54.f),
        sf::Vector2f(190.f, 38.f),
        ButtonStyle::Ghost,
        10.f
    ));
    btnStExport->setFontSize(Theme::scaleFont(13));
    btnStExport->setCustomColors(sf::Color::White, sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(241, 245, 249));
    btnStExport->setOutline(1.f, sf::Color(226, 232, 240));
    btnStExport->setTextColor(sf::Color(51, 65, 85));
    btnStExport->setVisible(false);
    btnStExport->setEnabled(false);
    btnStExport->setOnClick([this]() {
        std::ofstream out("DATA/xuat_bao_cao_suat_chieu.csv");
        if (out.is_open()) {
            out << "MÃ SUẤT,MÃ PHIM,TÊN PHIM,MÃ PHÒNG,TÊN PHÒNG,NGÀY CHIẾU,GIỜ BẮT ĐẦU,GIỜ KẾT THÚC,GIÁ VÉ\n";
            for (const auto& st : showtimeList) {
                std::string pName = st.getMaPhim();
                for (const auto& m : movieList) { if (m.getMaPhim() == st.getMaPhim()) { pName = m.getTenPhim(); break; } }
                std::string rName = st.getMaPhong();
                for (const auto& r : roomList) { if (r.getMaPhong() == st.getMaPhong()) { rName = r.getTenPhong(); break; } }
                out << st.getMaSuatChieu() << "," << st.getMaPhim() << ",\"" << pName << "\"," << st.getMaPhong() << ",\"" << rName << "\","
                    << st.getNgayChieu() << "," << st.getGioBatDau() << "," << st.getGioKetThuc() << "," << static_cast<long long>(st.getGiaVeCoBan()) << "\n";
            }
            out.close();
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "XUAT_BAO_CAO", "Xuat bao cao suat chieu ra CSV");
            if (confirmPopup) {
                confirmPopup->show("XUẤT BÁO CÁO THÀNH CÔNG", "Đã xuất báo cáo lịch chiếu ra tệp DATA/xuat_bao_cao_suat_chieu.csv", ButtonStyle::Primary, "Đóng", "");
            }
        }
    });

    btnStNew = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Tạo Suất Chiếu Mới",
        sf::Vector2f(rightColX + rightColW - 160.f, 54.f),
        sf::Vector2f(160.f, 38.f),
        ButtonStyle::Primary,
        10.f
    ));
    btnStNew->setFontSize(Theme::scaleFont(13));
    btnStNew->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(203, 213, 225));
    btnStNew->setOnClick([this]() {
        selectedShowtimeRowIdx = -1;
        stFormMovieIdx = -1;
        stFormRoomIdx = -1;
        if (stMovieDropdown) stMovieDropdown->setSelectedIndex(-1);
        if (stRoomFormDropdown) stRoomFormDropdown->setSelectedIndex(-1);
        if (inputStTime) inputStTime->setText("");
        if (inputStDate) inputStDate->setText("");
        stLastValidMinutes = -1;
        refreshFormMovieDropdownForDate();
    });

    // Sub-Tabs (y = ST_TAB_Y, h = 38.f)
    btnStTabList = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Danh Sách Suất Chiếu",
        sf::Vector2f(leftColX, ST_TAB_Y),
        sf::Vector2f(230.f, 38.f),
        ButtonStyle::Primary,
        10.f
    ));
    btnStTabList->setFontSize(Theme::scaleFont(13));
    btnStTabList->setOnClick([this]() { showtimeSubTab = 0; showtimeCurrentPage = 0; stTimelineCalOpen = false; });

    btnStTabTimeline = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Timeline Phòng Chiếu",
        sf::Vector2f(leftColX + 240.f, ST_TAB_Y),
        sf::Vector2f(230.f, 38.f),
        ButtonStyle::Ghost,
        10.f
    ));
    btnStTabTimeline->setFontSize(Theme::scaleFont(13));
    btnStTabTimeline->setCustomColors(sf::Color::White, sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(241, 245, 249));
    btnStTabTimeline->setOutline(1.f, sf::Color(226, 232, 240));
    btnStTabTimeline->setTextColor(sf::Color(71, 85, 105));
    btnStTabTimeline->setOnClick([this]() { showtimeSubTab = 1; showtimeCurrentPage = 0; });

    btnStTabByMovie = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Lịch Chiếu Theo Phim",
        sf::Vector2f(leftColX + 480.f, ST_TAB_Y),
        sf::Vector2f(200.f, 38.f),
        ButtonStyle::Ghost,
        10.f
    ));
    btnStTabByMovie->setFontSize(Theme::scaleFont(13));
    btnStTabByMovie->setCustomColors(sf::Color::White, sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(241, 245, 249));
    btnStTabByMovie->setOutline(1.f, sf::Color(226, 232, 240));
    btnStTabByMovie->setTextColor(sf::Color(71, 85, 105));
    btnStTabByMovie->setOnClick([this]() { showtimeSubTab = 2; showtimeCurrentPage = 0; stTimelineCalOpen = false; });

    // Filter Bar (y = ST_FILTER_Y, h = 38.f) - Perfectly spanning 880px
    stSearchInput = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(leftColX, ST_FILTER_Y),
        sf::Vector2f(230.f, 38.f),
        "Tìm phim, phòng, mã ST...",
        Theme::SizeBody
    ));
    stSearchInput->setTextInset(32.f);
    stSearchInput->setColors(sf::Color::White, sf::Color(226, 232, 240), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    stSearchInput->setCornerRadius(8.f);

    std::vector<std::string> movieFilterOpts = {"Tất cả các phim"};
    for (const auto& m : movieList) {
        movieFilterOpts.push_back(m.getMaPhim() + " - " + m.getTenPhim());
    }
    stMovieFilterDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(leftColX + 240.f, ST_FILTER_Y),
        sf::Vector2f(190.f, 38.f),
        movieFilterOpts,
        0
    ));
    stMovieFilterDropdown->setFontSize(Theme::scaleFont(13));
    stMovieFilterDropdown->setLightStyle(true);
    stMovieFilterDropdown->setMaxVisibleItems(6);
    stMovieFilterDropdown->setOnSelect([this](int idx, const std::string& val) {
        if (idx == 0) stMovieFilterVal = "";
        else if (idx - 1 < static_cast<int>(movieList.size())) {
            stMovieFilterVal = movieList[idx - 1].getMaPhim();
        }
        showtimeCurrentPage = 0;
    });

    std::string today = stTodayStr();
    std::vector<std::string> dateOpts = {"Tất cả các ngày", "Hôm nay (" + today + ")"};
    std::set<std::string> seenDates;
    for (const auto& st : showtimeList) {
        std::string d = st.getNgayChieu();
        if (!d.empty() && d != today && seenDates.find(d) == seenDates.end()) {
            seenDates.insert(d);
            dateOpts.push_back(d);
        }
    }
    stDateDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(leftColX + 440.f, ST_FILTER_Y),
        sf::Vector2f(180.f, 38.f),
        dateOpts,
        0
    ));
    stDateDropdown->setFontSize(Theme::scaleFont(13));
    stDateDropdown->setLightStyle(true);
    stDateDropdown->setMaxVisibleItems(5);
    stDateDropdown->setOnSelect([this](int idx, const std::string& val) {
        if (idx == 0) stDateFilterVal = "";
        else if (idx == 1) stDateFilterVal = stTodayStr();
        else stDateFilterVal = val;
        showtimeCurrentPage = 0;
    });

    // btnStTodayQuick removed as requested: "Xoá khung chữ hôm nay bên cạnh lọc ngày"
    btnStTodayQuick.reset();

    std::vector<std::string> roomFilterOpts = {"Tất cả phòng"};
    for (const auto& r : roomList) {
        roomFilterOpts.push_back(r.getMaPhong() + " (" + r.getTenPhong() + ")");
    }
    stRoomDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(leftColX + 630.f, ST_FILTER_Y),
        sf::Vector2f(250.f, 38.f),
        roomFilterOpts,
        0
    ));
    stRoomDropdown->setFontSize(Theme::scaleFont(13));
    stRoomDropdown->setLightStyle(true);
    stRoomDropdown->setMaxVisibleItems(5);
    stRoomDropdown->setOnSelect([this](int idx, const std::string& val) {
        if (idx == 0) stRoomFilterVal = "";
        else if (idx - 1 < static_cast<int>(roomList.size())) {
            stRoomFilterVal = roomList[idx - 1].getMaPhong();
        }
        showtimeCurrentPage = 0;
    });

    // Form Inputs on Right Card
    float formX = rightColX + 20.f;
    float formW = rightColW - 40.f; // 480.f

    // 1. Movie Dropdown
    std::vector<std::string> movieOpts;
    for (const auto& m : movieList) {
        movieOpts.push_back(m.getTenPhim() + " (" + std::to_string(m.getThoiLuong()) + " phút)");
    }
    if (movieOpts.empty()) movieOpts.push_back("Chưa có phim");
    stMovieDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(formX, ST_FORM_MOVIE_Y),
        sf::Vector2f(formW, 38.f),
        movieOpts,
        0
    ));
    stMovieDropdown->setFontSize(Theme::scaleFont(13));
    stMovieDropdown->setLightStyle(true);
    stMovieDropdown->setPlaceholder("-- Chọn phim --");
    stMovieDropdown->setMaxVisibleItems(6);
    stMovieDropdown->setOnSelect([this](int idx, const std::string& val) {
        if (idx >= 0 && idx < static_cast<int>(stFilteredMovieIndices.size())) {
            stFormMovieIdx = stFilteredMovieIndices[idx];
        } else if (idx >= 0 && idx < static_cast<int>(movieList.size())) {
            stFormMovieIdx = idx;
        }
    });

    // 2. Room Dropdown
    std::vector<std::string> roomFormOpts;
    for (const auto& r : roomList) {
        roomFormOpts.push_back(r.getTenPhong() + " - " + r.getLoaiPhong() + " (" + std::to_string(r.getSucChua()) + " ghế)");
    }
    if (roomFormOpts.empty()) roomFormOpts.push_back("Chưa có phòng");
    stRoomFormDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(formX, ST_FORM_ROOM_Y),
        sf::Vector2f(formW, 38.f),
        roomFormOpts,
        0
    ));
    stRoomFormDropdown->setFontSize(Theme::scaleFont(13));
    stRoomFormDropdown->setLightStyle(true);
    stRoomFormDropdown->setPlaceholder("-- Chọn phòng --");
    stRoomFormDropdown->setMaxVisibleItems(5);
    stRoomFormDropdown->setOnSelect([this](int idx, const std::string& val) {
        if (idx >= 0 && idx < static_cast<int>(roomList.size())) {
            stFormRoomIdx = idx;
        }
    });

    // 3. Row: Date & Start Time
    float halfFormW = (formW - 14.f) / 2.f; // 233.f
    inputStDate = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formX, ST_FORM_DATE_Y),
        sf::Vector2f(halfFormW, 38.f),
        "Nhập ngày (DD/MM/YYYY)...",
        Theme::SizeBody
    ));
    inputStDate->setTextInset(14.f);
    inputStDate->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputStDate->setCornerRadius(8.f);
    inputStDate->setText("");

    inputStTime = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formX + halfFormW + 14.f, ST_FORM_DATE_Y),
        sf::Vector2f(halfFormW, 38.f),
        "Nhập giờ (vd: 09:30)...",
        Theme::SizeBody
    ));
    inputStTime->setTextInset(14.f);
    inputStTime->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputStTime->setCornerRadius(8.f);
    inputStTime->setText("");

    stCleaningMinutes = 0;
    btnStCleanMinus.reset();
    btnStCleanPlus.reset();
    btnStPreset10.reset();
    btnStPreset15.reset();
    btnStPreset20.reset();

    // 4. Form Action Buttons
    float aBtnW = (formW - 24.f) / 4.f; // ~114.f
    btnStSave = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Cập nhật",
        sf::Vector2f(formX, ST_FORM_BTN_ROW_Y),
        sf::Vector2f(aBtnW, 40.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnStSave->setFontSize(Theme::scaleFont(14));
    btnStSave->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(203, 213, 225));
    btnStSave->setOnClick([this]() {
        if (selectedShowtimeRowIdx < 0 || selectedShowtimeRowIdx >= static_cast<int>(showtimeList.size())) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng chọn một suất chiếu trong bảng để chỉnh sửa!", ButtonStyle::Primary, "Đóng", "");
            return;
        }
        std::string date = inputStDate ? inputStDate->getText() : "";
        if (date.empty()) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng tự nhập ngày chiếu theo định dạng DD/MM/YYYY (ví dụ: 25/11/2026)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        int mDropIdx = stMovieDropdown ? stMovieDropdown->getSelectedIndex() : -1;
        if (mDropIdx < 0) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng chọn phim chiếu!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        if (stFilteredMovieIndices.empty() || mDropIdx >= static_cast<int>(stFilteredMovieIndices.size())) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Không có phim nào hợp lệ cho ngày " + date + "!\nVui lòng kiểm tra lại ngày chiếu hoặc đợt công chiếu của phim.", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        int mIdx = stFilteredMovieIndices[mDropIdx];
        std::string mId = movieList[mIdx].getMaPhim();
        int dur = movieList[mIdx].getThoiLuong();

        int rIdx = stRoomFormDropdown ? stRoomFormDropdown->getSelectedIndex() : stFormRoomIdx;
        if (rIdx < 0 || rIdx >= static_cast<int>(roomList.size())) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng chọn phòng chiếu!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        std::string rId = roomList[rIdx].getMaPhong();

        std::string startT = inputStTime ? inputStTime->getText() : "";
        if (startT.empty()) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng tự nhập giờ bắt đầu suất chiếu (ví dụ: 09:30 hoặc 14:00)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        Showtime& cur = showtimeList[selectedShowtimeRowIdx];

        // Re-check if tickets have already been booked for this showtime before changing room/date/time
        sqlite3* dbConn = nullptr;
        int bookedTicketCount = 0;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK) {
            sqlite3_stmt* stmt = nullptr;
            std::string q = "SELECT COUNT(*) FROM tickets WHERE maSuatChieu = '" + cur.getMaSuatChieu() + "';";
            if (sqlite3_prepare_v2(dbConn, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                if (sqlite3_step(stmt) == SQLITE_ROW) bookedTicketCount = sqlite3_column_int(stmt, 0);
                sqlite3_finalize(stmt);
            }
            sqlite3_close(dbConn);
        }

        std::string err;
        std::string sFmt, eFmt;
        if (!validateShowtimeInput(date, startT, rId, mId, dur, cur.getMaSuatChieu(), showtimeList, movieList, roomList, err, sFmt, eFmt)) {
            if (confirmPopup) confirmPopup->show("LỖI KHÔNG HỢP LỆ", err, ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string normDate = DateFormat::normalizeDate(date);
        if (bookedTicketCount > 0 && (cur.getMaPhong() != rId || DateFormat::normalizeDate(cur.getNgayChieu()) != normDate || cur.getGioBatDau() != sFmt)) {
            if (confirmPopup) {
                confirmPopup->show("KHÔNG THỂ THAY ĐỔI LỊCH",
                    "Suất chiếu " + cur.getMaSuatChieu() + " đã có " + std::to_string(bookedTicketCount) + " vé được bán ra!\nKhông thể đổi phòng hoặc thay đổi ngày/giờ của suất chiếu đã có vé.",
                    ButtonStyle::Danger, "Đã hiểu", "");
            }
            return;
        }

        Showtime prevSt = cur;
        cur = Showtime(cur.getMaSuatChieu(), mId, rId, normDate, sFmt, eFmt, cur.getGiaVeCoBan() > 0 ? cur.getGiaVeCoBan() : 75000.0);
        if (!db.ghiDanhSachSuatChieu(showtimeList)) {
            cur = prevSt;
            if (confirmPopup) confirmPopup->show("LỖI CƠ SỞ DỮ LIỆU", "Không thể lưu suất chiếu xuống cơ sở dữ liệu! Đã hoàn tác thay đổi.", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "CAP_NHAT_SUAT_CHIEU", "Cap nhat suat: " + cur.getMaSuatChieu());
        refreshShowtimesDropdowns();
        syncShowtimeSelectionToForm(selectedShowtimeRowIdx);
        if (confirmPopup) confirmPopup->show("THÀNH CÔNG", "Đã cập nhật suất chiếu " + cur.getMaSuatChieu() + " thành công!", ButtonStyle::Primary, "Đóng", "");
    });

    btnStCreate = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Thêm mới",
        sf::Vector2f(formX + aBtnW + 8.f, ST_FORM_BTN_ROW_Y),
        sf::Vector2f(aBtnW, 40.f),
        ButtonStyle::Success,
        8.f
    ));
    btnStCreate->setFontSize(Theme::scaleFont(14));
    btnStCreate->setCustomColors(sf::Color(22, 163, 74), sf::Color(21, 128, 61), sf::Color(15, 118, 54), sf::Color(203, 213, 225));
    btnStCreate->setOnClick([this]() {
        std::string date = inputStDate ? inputStDate->getText() : "";
        if (date.empty()) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng tự nhập ngày chiếu theo định dạng DD/MM/YYYY (ví dụ: 25/11/2026)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        int mDropIdx = stMovieDropdown ? stMovieDropdown->getSelectedIndex() : -1;
        if (mDropIdx < 0) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng chọn phim chiếu!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        if (stFilteredMovieIndices.empty() || mDropIdx >= static_cast<int>(stFilteredMovieIndices.size())) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Không có phim nào hợp lệ cho ngày " + date + "!\nVui lòng kiểm tra lại ngày chiếu hoặc đợt công chiếu của phim.", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        int mIdx = stFilteredMovieIndices[mDropIdx];
        std::string mId = movieList[mIdx].getMaPhim();
        int dur = movieList[mIdx].getThoiLuong();

        int rIdx = stRoomFormDropdown ? stRoomFormDropdown->getSelectedIndex() : stFormRoomIdx;
        if (rIdx < 0 || rIdx >= static_cast<int>(roomList.size())) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng chọn phòng chiếu!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        std::string rId = roomList[rIdx].getMaPhong();

        std::string startT = inputStTime ? inputStTime->getText() : "";
        if (startT.empty()) {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng tự nhập giờ bắt đầu suất chiếu (ví dụ: 09:30 hoặc 14:00)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string err;
        std::string sFmt, eFmt;
        if (!validateShowtimeInput(date, startT, rId, mId, dur, "", showtimeList, movieList, roomList, err, sFmt, eFmt)) {
            if (confirmPopup) confirmPopup->show("LỖI KHÔNG HỢP LỆ", err, ButtonStyle::Danger, "Đóng", "");
            return;
        }

        int nextNum = 1;
        std::string nextCode;
        bool exists = false;
        do {
            char buf[16];
            snprintf(buf, sizeof(buf), "SC%02d", nextNum++);
            nextCode = buf;
            exists = false;
            for (const auto& s : showtimeList) { if (s.getMaSuatChieu() == nextCode) { exists = true; break; } }
        } while (exists);

        std::string normDate = DateFormat::normalizeDate(date);
        double roomBasePrice = 75000.0;
        for (const auto& r : roomList) {
            if (r.getMaPhong() == rId) {
                std::string lp = r.getLoaiPhong();
                if (lp == "IMAX") roomBasePrice = 150000.0;
                else if (lp == "3D") roomBasePrice = 80000.0;
                else if (lp == "VIP") roomBasePrice = 100000.0;
                else roomBasePrice = 65000.0;
                break;
            }
        }
        for (const auto& s : showtimeList) {
            if (s.getMaPhong() == rId && s.getGiaVeCoBan() > 10000.0) {
                roomBasePrice = s.getGiaVeCoBan();
                break;
            }
        }
        Showtime newSt(nextCode, mId, rId, normDate, sFmt, eFmt, roomBasePrice);
        showtimeList.push_back(newSt);
        if (!db.ghiDanhSachSuatChieu(showtimeList)) {
            showtimeList.pop_back();
            if (confirmPopup) confirmPopup->show("LỖI CƠ SỞ DỮ LIỆU", "Không thể ghi suất chiếu mới xuống cơ sở dữ liệu!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        refreshShowtimesDropdowns();
        selectedShowtimeRowIdx = static_cast<int>(showtimeList.size()) - 1;
        showtimeCurrentPage = selectedShowtimeRowIdx / 4;
        syncShowtimeSelectionToForm(selectedShowtimeRowIdx);
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_SUAT_CHIEU", "Them suat chieu moi: " + nextCode);
        if (confirmPopup) confirmPopup->show("THÀNH CÔNG", "Đã tạo suất chiếu mới: " + nextCode, ButtonStyle::Primary, "Đóng", "");
    });

    btnStDelete = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Xóa suất",
        sf::Vector2f(formX + (aBtnW + 8.f) * 2.f, ST_FORM_BTN_ROW_Y),
        sf::Vector2f(aBtnW, 40.f),
        ButtonStyle::Danger,
        8.f
    ));
    btnStDelete->setFontSize(Theme::scaleFont(14));
    btnStDelete->setCustomColors(sf::Color(254, 242, 242), sf::Color(254, 226, 226), sf::Color(252, 165, 165), sf::Color(241, 245, 249));
    btnStDelete->setOutline(1.f, sf::Color(254, 202, 202));
    btnStDelete->setTextColor(sf::Color(220, 38, 38));
    btnStDelete->setOnClick([this]() {
        if (selectedShowtimeRowIdx >= 0 && selectedShowtimeRowIdx < static_cast<int>(showtimeList.size())) {
            std::string code = showtimeList[selectedShowtimeRowIdx].getMaSuatChieu();

            // Re-check if tickets exist for this showtime before deletion
            sqlite3* dbConn = nullptr;
            int bookedTicketCount = 0;
            if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK) {
                sqlite3_stmt* stmt = nullptr;
                std::string q = "SELECT COUNT(*) FROM tickets WHERE maSuatChieu = '" + code + "';";
                if (sqlite3_prepare_v2(dbConn, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                    if (sqlite3_step(stmt) == SQLITE_ROW) bookedTicketCount = sqlite3_column_int(stmt, 0);
                    sqlite3_finalize(stmt);
                }
                sqlite3_close(dbConn);
            }
            if (bookedTicketCount > 0) {
                if (confirmPopup) {
                    confirmPopup->show("KHÔNG THỂ XÓA SUẤT CHIẾU",
                        "Suất chiếu " + code + " đã phát sinh " + std::to_string(bookedTicketCount) + " vé trong hệ thống!\nĐể đảm bảo toàn vẹn dữ liệu vé và lịch sử doanh thu, không được xóa suất chiếu đã có vé.",
                        ButtonStyle::Danger, "Đã hiểu", "");
                }
                return;
            }

            std::vector<Showtime> backup = showtimeList;
            showtimeList.erase(showtimeList.begin() + selectedShowtimeRowIdx);
            if (!db.ghiDanhSachSuatChieu(showtimeList)) {
                showtimeList = backup;
                if (confirmPopup) confirmPopup->show("LỖI CƠ SỞ DỮ LIỆU", "Không thể xóa suất chiếu khỏi cơ sở dữ liệu!", ButtonStyle::Danger, "Đóng", "");
                return;
            }
            refreshShowtimesDropdowns();
            if (selectedShowtimeRowIdx >= static_cast<int>(showtimeList.size())) {
                selectedShowtimeRowIdx = static_cast<int>(showtimeList.size()) - 1;
            }
            if (selectedShowtimeRowIdx >= 0) {
                syncShowtimeSelectionToForm(selectedShowtimeRowIdx);
            }
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "XOA_SUAT_CHIEU", "Xoa suat chieu: " + code);
            if (confirmPopup) confirmPopup->show("THÀNH CÔNG", "Đã xóa suất chiếu " + code + "!", ButtonStyle::Primary, "Đóng", "");
        } else {
            if (confirmPopup) confirmPopup->show("THÔNG BÁO", "Vui lòng chọn một suất chiếu để xóa!", ButtonStyle::Primary, "Đóng", "");
        }
    });

    btnStReset = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Đặt lại",
        sf::Vector2f(formX + (aBtnW + 8.f) * 3.f, ST_FORM_BTN_ROW_Y),
        sf::Vector2f(aBtnW, 40.f),
        ButtonStyle::Ghost,
        8.f
    ));
    btnStReset->setFontSize(Theme::scaleFont(14));
    btnStReset->setCustomColors(sf::Color::White, sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(241, 245, 249));
    btnStReset->setOutline(1.f, sf::Color(226, 232, 240));
    btnStReset->setTextColor(sf::Color(71, 85, 105));
    btnStReset->setOnClick([this]() {
        selectedShowtimeRowIdx = -1;
        stFormMovieIdx = -1;
        stFormRoomIdx = -1;
        if (stMovieDropdown) stMovieDropdown->setSelectedIndex(-1);
        if (stRoomFormDropdown) stRoomFormDropdown->setSelectedIndex(-1);
        if (inputStTime) inputStTime->setText("");
        if (inputStDate) inputStDate->setText("");
        stLastValidMinutes = -1;
        refreshFormMovieDropdownForDate();
    });

    selectedShowtimeRowIdx = -1;
    stFormMovieIdx = -1;
    stFormRoomIdx = -1;
    if (inputStTime) inputStTime->setText("");
    if (inputStDate) inputStDate->setText("");
    stLastValidMinutes = -1;
    refreshShowtimesDropdowns();
    if (stMovieDropdown) stMovieDropdown->setSelectedIndex(-1);
    if (stRoomFormDropdown) stRoomFormDropdown->setSelectedIndex(-1);
}

void CinemaUIApp::renderShowtimesView() {
    float contentAreaW = 1728.f - sidebarWidth; // 1468.f
    float leftColX = sidebarWidth + 24.f;       // 284.f
    float leftColW = 880.f;
    float rightColX = leftColX + leftColW + 20.f; // 1184.f
    float rightColW = 520.f;

    // 1. Soft slate-white canvas background (#f8fafc)
    window.clear(sf::Color(248, 250, 252));

    // ==========================================
    // 2. TOP USER STRIP (y = 12.f)
    // ==========================================
    float topNavY = 12.f;

    // Right User Pill
    float uPillW = 240.f;
    float uPillX = rightColX + rightColW - uPillW;
    RoundedRectRenderer::render(window, sf::Vector2f(uPillX, topNavY - 4.f), sf::Vector2f(uPillW, 26.f), 13.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    sf::CircleShape uAv(8.f);
    uAv.setFillColor(sf::Color(2, 132, 199));
    uAv.setPosition(uPillX + 4.f, topNavY + 1.f);
    window.draw(uAv);

    sf::Text uIni(toSfString("AD"), Theme::FontPrimary, Theme::scaleFont(9));
    uIni.setStyle(sf::Text::Bold);
    uIni.setFillColor(sf::Color::White);
    uIni.setPosition(uPillX + 5.5f, topNavY + 2.f);
    window.draw(uIni);

    std::string dispUser = (currentUserName.empty() || currentUserName == "Chưa đăng nhập") ? "Admin" : currentUserName;
    std::string dispRole = currentUserRole.empty() ? "Quản trị viên" : currentUserRole;
    sf::Text uName(toSfString(dispUser + " (" + dispRole + ")"), Theme::FontPrimary, Theme::scaleFont(10));
    uName.setStyle(sf::Text::Bold);
    uName.setFillColor(sf::Color(30, 41, 59));
    uName.setPosition(uPillX + 24.f, topNavY + 1.f);
    window.draw(uName);

    // ==========================================
    // 3. MAIN HEADER TITLE CARD (y = ST_HEADER_Y = 38.f, h = 68.f)
    // ==========================================
    float titleCardY = ST_HEADER_Y;
    float titleCardH = 68.f;
    float totalW = leftColW + 20.f + rightColW; // 1420.f
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, titleCardY), sf::Vector2f(totalW, titleCardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    // Left Icon Square (Sky Blue with Clock/Calendar)
    float iconBoxX = leftColX + 16.f;
    float iconBoxY = titleCardY + 12.f;
    RoundedRectRenderer::render(window, sf::Vector2f(iconBoxX, iconBoxY), sf::Vector2f(44.f, 44.f), 10.f, sf::Color(2, 132, 199));

    // Clock icon
    sf::CircleShape cClock(10.f);
    cClock.setPosition(iconBoxX + 12.f, iconBoxY + 12.f);
    cClock.setFillColor(sf::Color::Transparent);
    cClock.setOutlineThickness(2.f);
    cClock.setOutlineColor(sf::Color::White);
    window.draw(cClock);

    sf::RectangleShape cHandH(sf::Vector2f(6.f, 2.f));
    cHandH.setPosition(iconBoxX + 22.f, iconBoxY + 22.f);
    cHandH.setFillColor(sf::Color::White);
    window.draw(cHandH);

    sf::RectangleShape cHandV(sf::Vector2f(2.f, 6.f));
    cHandV.setPosition(iconBoxX + 22.f, iconBoxY + 16.f);
    cHandV.setFillColor(sf::Color::White);
    window.draw(cHandV);

    // Title: QUẢN LÝ SUẤT CHIẾU (vertically centered inside header card)
    sf::Text mainTitle(toSfString("QUẢN LÝ SUẤT CHIẾU"), Theme::FontTitle, Theme::scaleFont(20));
    mainTitle.setStyle(sf::Text::Bold);
    mainTitle.setFillColor(sf::Color(15, 23, 42));
    sf::FloatRect mtB = mainTitle.getLocalBounds();
    mainTitle.setPosition(leftColX + 72.f, std::round(titleCardY + (titleCardH - mtB.height) * 0.5f - mtB.top));
    window.draw(mainTitle);

    // Top action button (Create new)
    if (btnStNew) btnStNew->draw(window);

    // ==========================================
    // 4. SUB-TABS BAR (y = ST_TAB_Y = 118.f, h = 38.f)
    // ==========================================
    if (btnStTabList) {
        btnStTabList->setCustomColors(showtimeSubTab == 0 ? sf::Color(2, 132, 199) : sf::Color::White,
                                      sf::Color(241, 245, 249), sf::Color(226, 232, 240),
                                      showtimeSubTab == 0 ? sf::Color(2, 132, 199) : sf::Color::White);
        btnStTabList->setTextColor(showtimeSubTab == 0 ? sf::Color::White : sf::Color(71, 85, 105));
        btnStTabList->setOutline(showtimeSubTab == 0 ? 0.f : 1.f, sf::Color(226, 232, 240));
        btnStTabList->draw(window);

        // Badge count inside Tab 1
        char cBuf[16];
        snprintf(cBuf, sizeof(cBuf), "%02zu", showtimeList.size());
        RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 188.f, ST_TAB_Y + 8.f), sf::Vector2f(32.f, 22.f), 11.f,
                                    showtimeSubTab == 0 ? sf::Color(3, 105, 161) : sf::Color(241, 245, 249));
        sf::Text cntTxt(cBuf, Theme::FontPrimary, Theme::scaleFont(11));
        cntTxt.setStyle(sf::Text::Bold);
        cntTxt.setFillColor(showtimeSubTab == 0 ? sf::Color::White : sf::Color(100, 116, 139));
        cntTxt.setPosition(leftColX + 195.f, ST_TAB_Y + 11.f);
        window.draw(cntTxt);
    }

    if (btnStTabTimeline) {
        btnStTabTimeline->setCustomColors(showtimeSubTab == 1 ? sf::Color(2, 132, 199) : sf::Color::White,
                                          sf::Color(241, 245, 249), sf::Color(226, 232, 240),
                                          showtimeSubTab == 1 ? sf::Color(2, 132, 199) : sf::Color::White);
        btnStTabTimeline->setTextColor(showtimeSubTab == 1 ? sf::Color::White : sf::Color(71, 85, 105));
        btnStTabTimeline->setOutline(showtimeSubTab == 1 ? 0.f : 1.f, sf::Color(226, 232, 240));
        btnStTabTimeline->draw(window);

        // Badge inside Tab 2
        char rBuf[16];
        snprintf(rBuf, sizeof(rBuf), "%02zu", roomList.size());
        RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 240.f + 188.f, ST_TAB_Y + 8.f), sf::Vector2f(32.f, 22.f), 11.f,
                                    showtimeSubTab == 1 ? sf::Color(3, 105, 161) : sf::Color(241, 245, 249));
        sf::Text tmTxt(rBuf, Theme::FontPrimary, Theme::scaleFont(11));
        tmTxt.setStyle(sf::Text::Bold);
        tmTxt.setFillColor(showtimeSubTab == 1 ? sf::Color::White : sf::Color(100, 116, 139));
        tmTxt.setPosition(leftColX + 240.f + 195.f, ST_TAB_Y + 11.f);
        window.draw(tmTxt);
    }

    if (btnStTabByMovie) {
        btnStTabByMovie->setCustomColors(showtimeSubTab == 2 ? sf::Color(2, 132, 199) : sf::Color::White,
                                         sf::Color(241, 245, 249), sf::Color(226, 232, 240),
                                         showtimeSubTab == 2 ? sf::Color(2, 132, 199) : sf::Color::White);
        btnStTabByMovie->setTextColor(showtimeSubTab == 2 ? sf::Color::White : sf::Color(71, 85, 105));
        btnStTabByMovie->setOutline(showtimeSubTab == 2 ? 0.f : 1.f, sf::Color(226, 232, 240));
        btnStTabByMovie->draw(window);
    }

    // ==========================================
    // 5. FILTER BAR (y = ST_FILTER_Y = 166.f, h = 38.f)
    // ==========================================
    if (stSearchInput) stSearchInput->draw(window);
    // Mini search lens icon
    sf::CircleShape lens(4.5f);
    lens.setFillColor(sf::Color::Transparent);
    lens.setOutlineThickness(1.5f);
    lens.setOutlineColor(sf::Color(148, 163, 184));
    lens.setPosition(leftColX + 14.f, ST_FILTER_Y + 11.f);
    window.draw(lens);
    sf::RectangleShape handle(sf::Vector2f(4.f, 1.5f));
    handle.rotate(45.f);
    handle.setFillColor(sf::Color(148, 163, 184));
    handle.setPosition(leftColX + 21.f, ST_FILTER_Y + 19.f);
    window.draw(handle);

    if (stMovieFilterDropdown) stMovieFilterDropdown->draw(window);
    if (stDateDropdown) stDateDropdown->draw(window);
    if (stRoomDropdown) stRoomDropdown->draw(window);

    // ==========================================
    // 6. MAIN CONTENT CARDS (y = ST_CARD_Y = 214.f, h = ST_CARD_H = 616.f)
    // ==========================================
    float cardY = ST_CARD_Y;
    float cardH = ST_CARD_H;

    // ------------------------------------------
    // LEFT CARD: Danh Sách Suất Chiếu Trực Quan / Timeline / Lịch Theo Phim
    // ------------------------------------------
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, cardY), sf::Vector2f(leftColW, cardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    if (showtimeSubTab == 0) {
        // ==========================================
        // SUBTAB 0: DANH SÁCH BẢNG SUẤT CHIẾU TRỰC QUAN
        // ==========================================
        sf::CircleShape lDot(4.f);
        lDot.setFillColor(sf::Color(2, 132, 199));
        lDot.setPosition(leftColX + 20.f, cardY + 18.f);
        window.draw(lDot);

        sf::Text lTitle(toSfString("Danh Sách Suất Chiếu Trực Quan"), Theme::FontPrimary, Theme::scaleFont(15));
        lTitle.setStyle(sf::Text::Bold);
        lTitle.setFillColor(sf::Color(15, 23, 42));
        lTitle.setPosition(leftColX + 34.f, cardY + 12.f);
        window.draw(lTitle);

        char cntTodayBuf[32];
        snprintf(cntTodayBuf, sizeof(cntTodayBuf), "%zu Suất trong hệ thống", showtimeList.size());
        float cTBX = leftColX + 34.f + lTitle.getLocalBounds().width + 10.f;
        RoundedRectRenderer::render(window, sf::Vector2f(cTBX, cardY + 13.f), sf::Vector2f(145.f, 22.f), 11.f, sf::Color(224, 242, 254), 1.f, sf::Color(186, 230, 253));
        sf::Text cTBTxt(toSfString(cntTodayBuf), Theme::FontPrimary, Theme::scaleFont(10));
        cTBTxt.setStyle(sf::Text::Bold);
        cTBTxt.setFillColor(sf::Color(2, 132, 199));
        cTBTxt.setPosition(cTBX + 8.f, cardY + 16.f);
        window.draw(cTBTxt);

        // Table Column Header Row
        float tblHdrY = cardY + 44.f;
        RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 8.f, tblHdrY), sf::Vector2f(leftColW - 16.f, 28.f), 6.f, sf::Color(248, 250, 252));

        sf::Text th1(toSfString("MÃ ST"), Theme::FontPrimary, Theme::scaleFont(11));
        th1.setStyle(sf::Text::Bold); th1.setFillColor(sf::Color(100, 116, 139));
        th1.setPosition(leftColX + 24.f, tblHdrY + 6.f);
        window.draw(th1);

        sf::Text th2(toSfString("PHIM & ĐỊNH DẠNG"), Theme::FontPrimary, Theme::scaleFont(11));
        th2.setStyle(sf::Text::Bold); th2.setFillColor(sf::Color(100, 116, 139));
        th2.setPosition(leftColX + 96.f, tblHdrY + 6.f);
        window.draw(th2);

        sf::Text th3(toSfString("PHÒNG CHIẾU"), Theme::FontPrimary, Theme::scaleFont(11));
        th3.setStyle(sf::Text::Bold); th3.setFillColor(sf::Color(100, 116, 139));
        th3.setPosition(leftColX + 410.f, tblHdrY + 6.f);
        window.draw(th3);

        sf::Text th4(toSfString("KHUNG GIỜ CHIẾU"), Theme::FontPrimary, Theme::scaleFont(11));
        th4.setStyle(sf::Text::Bold); th4.setFillColor(sf::Color(100, 116, 139));
        th4.setPosition(leftColX + 624.f, tblHdrY + 6.f);
        window.draw(th4);

        sf::Text th5(toSfString("THAO TÁC"), Theme::FontPrimary, Theme::scaleFont(11));
        th5.setStyle(sf::Text::Bold); th5.setFillColor(sf::Color(100, 116, 139));
        th5.setPosition(leftColX + 780.f, tblHdrY + 6.f);
        window.draw(th5);

        // Filter showtimes matching current search & dropdown filters (Case- and diacritic-insensitive!)
        std::string q = stSearchInput ? stSearchInput->getText() : "";
        std::string qClean = removeVietnameseDiacritics(q);

        std::vector<int> visibleIdx;
        for (size_t i = 0; i < showtimeList.size(); ++i) {
            if (!stDateFilterVal.empty() && showtimeList[i].getNgayChieu() != stDateFilterVal) continue;
            if (!stRoomFilterVal.empty() && showtimeList[i].getMaPhong() != stRoomFilterVal) continue;
            if (!stMovieFilterVal.empty() && showtimeList[i].getMaPhim() != stMovieFilterVal) continue;
            if (!qClean.empty()) {
                std::string scClean = removeVietnameseDiacritics(showtimeList[i].getMaSuatChieu());
                std::string spClean = removeVietnameseDiacritics(showtimeList[i].getMaPhong());
                std::string smClean = removeVietnameseDiacritics(showtimeList[i].getMaPhim());
                std::string pName = "";
                auto itP = s_movieTitleCache.find(showtimeList[i].getMaPhim());
                if (itP != s_movieTitleCache.end()) pName = itP->second;
                std::string pNameClean = removeVietnameseDiacritics(pName);

                std::string rName = "";
                auto itR = s_roomNameCache.find(showtimeList[i].getMaPhong());
                if (itR != s_roomNameCache.end()) rName = itR->second;
                std::string rNameClean = removeVietnameseDiacritics(rName);

                if (scClean.find(qClean) == std::string::npos &&
                    spClean.find(qClean) == std::string::npos &&
                    smClean.find(qClean) == std::string::npos &&
                    pNameClean.find(qClean) == std::string::npos &&
                    rNameClean.find(qClean) == std::string::npos) {
                    continue;
                }
            }
            visibleIdx.push_back(static_cast<int>(i));
        }

        int totalVisible = static_cast<int>(visibleIdx.size());
        int totalPages = std::max(1, (totalVisible + 3) / 4);
        if (showtimeCurrentPage >= totalPages) showtimeCurrentPage = totalPages - 1;
        if (showtimeCurrentPage < 0) showtimeCurrentPage = 0;

        int startIdx = showtimeCurrentPage * 4;
        int endIdx = std::min(startIdx + 4, totalVisible);

        float rowStartY = tblHdrY + 34.f;
        float rowH = 118.f; // Fits doubled poster 76x100 comfortably!

        // Supersampled icons for Sửa (Pencil) & Xóa (Trash) like in Phim & Thể Loại
        static sf::Texture stPencilTex, stTrashTex;
        static bool stActionIconsReady = false;
        if (!stActionIconsReady) {
            const int icS = 26;
            sf::Image pImg, tImg;
            pImg.create(icS, icS, sf::Color(0, 0, 0, 0));
            tImg.create(icS, icS, sf::Color(0, 0, 0, 0));

            auto distSeg = [](float px, float py, float ax, float ay, float bx, float by) -> float {
                float vx = bx - ax, vy = by - ay;
                float wx = px - ax, wy = py - ay;
                float c1 = vx * wx + vy * wy;
                if (c1 <= 0.f) return std::sqrt(wx * wx + wy * wy);
                float c2 = vx * vx + vy * vy;
                if (c2 <= c1) return std::sqrt((px - bx) * (px - bx) + (py - by) * (py - by));
                float b = c1 / c2;
                float pbx = ax + b * vx, pby = ay + b * vy;
                return std::sqrt((px - pbx) * (px - pbx) + (py - pby) * (py - pby));
            };

            for (int py = 0; py < icS; ++py) {
                for (int px = 0; px < icS; ++px) {
                    int pHits = 0, tHits = 0;
                    for (int sy = 0; sy < 4; ++sy) {
                        for (int sx = 0; sx < 4; ++sx) {
                            float fx = (px + (sx + 0.5f) * 0.25f) - icS * 0.5f;
                            float fy = (py + (sy + 0.5f) * 0.25f) - icS * 0.5f;

                            float u = (fx - fy) * 0.70710678f;
                            float v = (fx + fy) * 0.70710678f;
                            bool inPencil = false;
                            if (u >= -3.2f && u <= 5.2f && std::fabs(v) <= 2.1f) {
                                bool border = (std::fabs(v) >= 1.0f) || (u >= 4.1f) || (std::fabs(u - 2.4f) <= 0.55f) || (std::fabs(u + 3.0f) <= 0.5f);
                                if (border) inPencil = true;
                            }
                            if (u >= -6.2f && u < -3.2f) {
                                float maxV = ((u + 6.2f) / 3.0f) * 2.1f;
                                if (std::fabs(v) <= maxV && (std::fabs(v) >= maxV - 1.1f || u <= -4.8f)) {
                                    inPencil = true;
                                }
                            }
                            if (inPencil) pHits++;

                            bool inTrash = false;
                            if (distSeg(fx, fy, -5.8f, -4.6f, 5.8f, -4.6f) <= 0.75f) inTrash = true;
                            if (fy >= -7.0f && fy <= -4.6f && std::fabs(fx) <= 2.4f) {
                                if (fy <= -5.8f || std::fabs(fx) >= 1.25f) inTrash = true;
                            }
                            if (distSeg(fx, fy, -4.5f, -4.2f, -3.8f, 6.2f) <= 0.7f) inTrash = true;
                            if (distSeg(fx, fy,  4.5f, -4.2f,  3.8f, 6.2f) <= 0.7f) inTrash = true;
                            if (distSeg(fx, fy, -3.8f,  6.2f,  3.8f, 6.2f) <= 0.7f) inTrash = true;
                            if (distSeg(fx, fy, -1.5f, -1.8f, -1.3f, 3.8f) <= 0.6f) inTrash = true;
                            if (distSeg(fx, fy,  1.5f, -1.8f,  1.3f, 3.8f) <= 0.6f) inTrash = true;

                            if (inTrash) tHits++;
                        }
                    }
                    if (pHits > 0) {
                        pImg.setPixel(px, py, sf::Color(51, 65, 85, static_cast<sf::Uint8>((pHits * 255) / 16)));
                    }
                    if (tHits > 0) {
                        tImg.setPixel(px, py, sf::Color(220, 38, 38, static_cast<sf::Uint8>((tHits * 255) / 16)));
                    }
                }
            }
            stPencilTex.loadFromImage(pImg);
            stPencilTex.setSmooth(true);
            stTrashTex.loadFromImage(tImg);
            stTrashTex.setSmooth(true);
            stActionIconsReady = true;
        }

        for (int r = startIdx; r < endIdx; ++r) {
            int actualIdx = visibleIdx[r];
            const Showtime& item = showtimeList[actualIdx];
            float ry = rowStartY + (r - startIdx) * rowH;
            bool isSel = (actualIdx == selectedShowtimeRowIdx);

            // Row background
            sf::Color rBgColor = isSel ? sf::Color(240, 249, 255) : ((r % 2 == 0) ? sf::Color::White : sf::Color(250, 250, 250));
            RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 8.f, ry), sf::Vector2f(leftColW - 16.f, rowH - 6.f), 8.f, rBgColor,
                                        isSel ? 1.5f : 1.f, isSel ? sf::Color(2, 132, 199) : sf::Color(241, 245, 249));

            if (isSel) {
                sf::RectangleShape selBar(sf::Vector2f(3.5f, rowH - 16.f));
                selBar.setPosition(leftColX + 10.f, ry + 5.f);
                selBar.setFillColor(sf::Color(2, 132, 199));
                window.draw(selBar);
            }

            // Col 1: Mã ST Pill
            RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 16.f, ry + 44.f), sf::Vector2f(56.f, 26.f), 6.f,
                                        isSel ? sf::Color(224, 242, 254) : sf::Color(240, 249, 255),
                                        1.f, isSel ? sf::Color(2, 132, 199) : sf::Color(186, 230, 253));
            sf::Text stCode(item.getMaSuatChieu(), Theme::FontPrimary, Theme::scaleFont(12));
            stCode.setStyle(sf::Text::Bold);
            stCode.setFillColor(sf::Color(2, 132, 199));
            stCode.setPosition(leftColX + 26.f, ry + 49.f);
            window.draw(stCode);

            // Col 2: Phim & Định dạng (Poster DOUBLED to 76x100!)
            float pX = leftColX + 80.f;
            float pY = ry + 9.f;
            RoundedRectRenderer::render(window, sf::Vector2f(pX, pY), sf::Vector2f(76.f, 100.f), 6.f, sf::Color(226, 232, 240), 1.f, sf::Color(203, 213, 225));

            auto pIt = moviePosterTextures.find(item.getMaPhim());
            if (pIt != moviePosterTextures.end() && pIt->second) {
                sf::Sprite spr(*pIt->second);
                sf::Vector2u tsz = pIt->second->getSize();
                if (tsz.x > 0 && tsz.y > 0) {
                    spr.setScale(76.f / static_cast<float>(tsz.x), 100.f / static_cast<float>(tsz.y));
                    spr.setPosition(pX, pY);
                    window.draw(spr);
                }
            }

            // Movie title + Genre info
            std::string movieTitle = item.getMaPhim();
            auto itT = s_movieTitleCache.find(item.getMaPhim());
            if (itT != s_movieTitleCache.end()) movieTitle = itT->second;

            std::string movieGenre = "Tình Cảm";
            auto itG = s_genreCache.find(item.getMaPhim());
            if (itG != s_genreCache.end()) movieGenre = itG->second;

            int movieDur = 120;
            auto itD = s_movieDurCache.find(item.getMaPhim());
            if (itD != s_movieDurCache.end()) movieDur = itD->second;

            float titleStartX = pX + 86.f;
            float rColX = leftColX + 410.f;
            float maxTitleW = (rColX - 14.f) - titleStartX;
            unsigned int titleFontSz = Theme::scaleFont(13);
            std::vector<sf::String> titleLines = wrapSfTextLines(Theme::FontPrimary, toSfString(movieTitle), titleFontSz, maxTitleW, sf::Text::Bold);
            size_t shownTitleLines = std::min<size_t>(2, titleLines.size());
            float lastLineW = 0.f;
            for (size_t tl = 0; tl < shownTitleLines; ++tl) {
                sf::Text mTitle(titleLines[tl], Theme::FontPrimary, titleFontSz);
                mTitle.setStyle(sf::Text::Bold);
                mTitle.setFillColor(sf::Color(15, 23, 42));
                mTitle.setPosition(titleStartX, ry + 24.f + static_cast<float>(tl) * 20.f);
                window.draw(mTitle);
                if (tl + 1 == shownTitleLines) lastLineW = mTitle.getLocalBounds().width;
            }

            // Badge 2D Phẳng (inline only if it fits before Phòng Chiếu; otherwise neatly below title)
            float badgeW = 64.f;
            float tagX = titleStartX + lastLineW + 8.f;
            float tagY = ry + 24.f + static_cast<float>(shownTitleLines - 1) * 20.f;
            if (shownTitleLines > 1 || tagX + badgeW > rColX - 12.f) {
                tagX = titleStartX;
                tagY = ry + 24.f + static_cast<float>(shownTitleLines) * 20.f + 4.f;
            }
            RoundedRectRenderer::render(window, sf::Vector2f(tagX, tagY), sf::Vector2f(badgeW, 18.f), 4.f, sf::Color(253, 242, 248), 1.f, sf::Color(251, 207, 232));
            sf::Text tagTxt(toSfString("2D Phẳng"), Theme::FontPrimary, Theme::scaleFont(9));
            tagTxt.setStyle(sf::Text::Bold);
            tagTxt.setFillColor(sf::Color(219, 39, 119));
            tagTxt.setPosition(tagX + 6.f, tagY + 2.f);
            window.draw(tagTxt);

            // Col 3: Phòng chiếu
            std::string roomName = item.getMaPhong();
            auto itR = s_roomNameCache.find(item.getMaPhong());
            if (itR != s_roomNameCache.end()) roomName = itR->second;

            int roomSeats = 100;
            auto itS = s_roomSeatCache.find(item.getMaPhong());
            if (itS != s_roomSeatCache.end()) roomSeats = itS->second;

            float tColX = leftColX + 624.f;
            sf::RectangleShape rIc(sf::Vector2f(10.f, 10.f));
            rIc.setPosition(rColX, ry + 36.f);
            rIc.setFillColor(sf::Color(2, 132, 199));
            window.draw(rIc);

            float maxRoomW = (tColX - 14.f) - (rColX + 16.f);
            unsigned int roomFontSz = Theme::scaleFont(12);
            sf::Text rTxt(wrapSfTextString(Theme::FontPrimary, toSfString(roomName), roomFontSz, maxRoomW, 2, sf::Text::Bold), Theme::FontPrimary, roomFontSz);
            rTxt.setStyle(sf::Text::Bold);
            rTxt.setFillColor(sf::Color(15, 23, 42));
            rTxt.setPosition(rColX + 16.f, ry + 32.f);
            window.draw(rTxt);

            // Warning badge if room is in TamNgung
            bool isRoomPaused = false;
            for (const auto& rm : roomList) {
                if (rm.getMaPhong() == item.getMaPhong() && rm.getTrangThaiPhong() == "TamNgung") {
                    isRoomPaused = true;
                    break;
                }
            }
            if (isRoomPaused) {
                sf::Text warnBadge(toSfString("Tạm ngưng"), Theme::FontPrimary, Theme::scaleFont(9));
                warnBadge.setStyle(sf::Text::Bold);
                warnBadge.setFillColor(sf::Color(220, 38, 38));
                sf::FloatRect wb = warnBadge.getLocalBounds();
                float badgeW = std::round(26.f + wb.width);
                RoundedRectRenderer::render(window, sf::Vector2f(rColX + 16.f, ry + 76.f), sf::Vector2f(badgeW, 20.f), 4.f, sf::Color(254, 242, 242), 1.f, sf::Color(252, 165, 165));
                sf::CircleShape warnDot(3.f);
                warnDot.setFillColor(sf::Color(220, 38, 38));
                warnDot.setPosition(rColX + 23.f, ry + 83.f);
                window.draw(warnDot);
                warnBadge.setPosition(std::round(rColX + 34.f - wb.left), std::round(ry + 76.f + (20.f - wb.height) / 2.f - wb.top));
                window.draw(warnBadge);
            }

            // Col 4: Khung giờ chiếu
            std::string timeSpan = item.getGioBatDau() + " -> " + item.getGioKetThuc();
            sf::Text tTxt(toSfString(timeSpan), Theme::FontPrimary, Theme::scaleFont(13));
            tTxt.setStyle(sf::Text::Bold);
            tTxt.setFillColor(sf::Color(15, 23, 42));
            tTxt.setPosition(tColX, ry + 34.f);
            window.draw(tTxt);

            // Col 5: Thao tác (Vector Sửa/Pencil & Xóa/Trash like Phim & Thể Loại)
            float aColX = leftColX + 780.f;
            float icY = ry + 46.f;

            // Sửa Button (Pencil)
            RoundedRectRenderer::render(window, sf::Vector2f(aColX, icY), sf::Vector2f(26.f, 26.f), 6.f, sf::Color(241, 245, 249));
            sf::Sprite editSpr(stPencilTex);
            editSpr.setPosition(aColX, icY);
            window.draw(editSpr);

            // Xóa Button (Trash)
            RoundedRectRenderer::render(window, sf::Vector2f(aColX + 32.f, icY), sf::Vector2f(26.f, 26.f), 6.f, sf::Color(254, 242, 242));
            sf::Sprite delSpr(stTrashTex);
            delSpr.setPosition(aColX + 32.f, icY);
            window.draw(delSpr);
        }

        // Pagination Footer inside Left Card
        float footPagingY = cardY + cardH - 36.f;

        float btnSz = 28.f;
        float btnGap = 6.f;
        float totalPagingW = (totalPages + 2) * btnSz + (totalPages + 1) * btnGap;
        float pgX = leftColX + leftColW - 20.f - totalPagingW;

        // Prev Button '<'
        RoundedRectRenderer::render(window, sf::Vector2f(pgX, footPagingY), sf::Vector2f(btnSz, btnSz), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
        sf::Text prevTxt("<", Theme::FontPrimary, Theme::scaleFont(12));
        prevTxt.setStyle(sf::Text::Bold);
        prevTxt.setFillColor(sf::Color(100, 116, 139));
        prevTxt.setPosition(pgX + 9.f, footPagingY + 4.f);
        window.draw(prevTxt);

        for (int p = 0; p < totalPages; ++p) {
            float pbX = pgX + (p + 1) * (btnSz + btnGap);
            bool isCurP = (p == showtimeCurrentPage);
            RoundedRectRenderer::render(window, sf::Vector2f(pbX, footPagingY), sf::Vector2f(btnSz, btnSz), 6.f,
                                        isCurP ? sf::Color(2, 132, 199) : sf::Color::White,
                                        1.f, isCurP ? sf::Color(2, 132, 199) : sf::Color(226, 232, 240));
            sf::Text pNum(std::to_string(p + 1), Theme::FontPrimary, Theme::scaleFont(11));
            pNum.setStyle(sf::Text::Bold);
            pNum.setFillColor(isCurP ? sf::Color::White : sf::Color(71, 85, 105));
            pNum.setPosition(pbX + (p >= 9 ? 6.f : 9.f), footPagingY + 4.f);
            window.draw(pNum);
        }

        // Next Button '>'
        float nextBtnX = pgX + (totalPages + 1) * (btnSz + btnGap);
        RoundedRectRenderer::render(window, sf::Vector2f(nextBtnX, footPagingY), sf::Vector2f(btnSz, btnSz), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
        sf::Text nextTxt(">", Theme::FontPrimary, Theme::scaleFont(12));
        nextTxt.setStyle(sf::Text::Bold);
        nextTxt.setFillColor(sf::Color(100, 116, 139));
        nextTxt.setPosition(nextBtnX + 9.f, footPagingY + 4.f);
        window.draw(nextTxt);
    }
    else if (showtimeSubTab == 1) {
        // ==========================================
        // SUBTAB 1: TIMELINE PHÒNG CHIẾU TRỰC QUAN (ALL 8 ROOMS + DATE NAVIGATOR)
        // ==========================================
        sf::CircleShape lDot(4.f);
        lDot.setFillColor(sf::Color(2, 132, 199));
        lDot.setPosition(leftColX + 20.f, cardY + 16.f);
        window.draw(lDot);

        sf::Text lTitle(toSfString("Timeline Phòng Chiếu Trực Quan"), Theme::FontPrimary, Theme::scaleFont(15));
        lTitle.setStyle(sf::Text::Bold);
        lTitle.setFillColor(sf::Color(15, 23, 42));
        lTitle.setPosition(leftColX + 34.f, cardY + 10.f);
        window.draw(lTitle);

        if (showtimeTimelineDate.empty()) showtimeTimelineDate = stTodayStr();
        if (!stDateFilterVal.empty()) showtimeTimelineDate = stDateFilterVal;
        std::string curDateDisplay = showtimeTimelineDate;

        // Calendar Date Picker Trigger Button on top right
        float dtBtnX = leftColX + leftColW - 176.f;
        float dtBtnY = cardY + 10.f;
        float dtBtnW = 156.f;
        float dtBtnH = 28.f;
        sf::Color dtBg = stTimelineCalOpen ? sf::Color(224, 242, 254) : sf::Color(248, 250, 252);
        sf::Color dtBorder = stTimelineCalOpen ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225);
        RoundedRectRenderer::render(window, sf::Vector2f(dtBtnX, dtBtnY), sf::Vector2f(dtBtnW, dtBtnH), 8.f, dtBg, 1.f, dtBorder);

        // Minimal calendar icon on left of date button
        sf::RectangleShape calBox(sf::Vector2f(13.f, 12.f));
        calBox.setPosition(dtBtnX + 12.f, dtBtnY + 9.f);
        calBox.setFillColor(sf::Color::Transparent);
        calBox.setOutlineThickness(1.3f);
        calBox.setOutlineColor(sf::Color(2, 132, 199));
        window.draw(calBox);
        sf::RectangleShape calTop(sf::Vector2f(13.f, 3.f));
        calTop.setPosition(dtBtnX + 12.f, dtBtnY + 9.f);
        calTop.setFillColor(sf::Color(2, 132, 199));
        window.draw(calTop);
        sf::RectangleShape calPin1(sf::Vector2f(1.5f, 3.f));
        calPin1.setPosition(dtBtnX + 15.f, dtBtnY + 6.5f);
        calPin1.setFillColor(sf::Color(2, 132, 199));
        window.draw(calPin1);
        sf::RectangleShape calPin2(sf::Vector2f(1.5f, 3.f));
        calPin2.setPosition(dtBtnX + 21.f, dtBtnY + 6.5f);
        calPin2.setFillColor(sf::Color(2, 132, 199));
        window.draw(calPin2);

        sf::Text dtBadgeTxt(toSfString(curDateDisplay), Theme::FontPrimary, Theme::scaleFont(12));
        dtBadgeTxt.setStyle(sf::Text::Bold);
        dtBadgeTxt.setFillColor(sf::Color(15, 23, 42));
        sf::FloatRect dtb = dtBadgeTxt.getLocalBounds();
        dtBadgeTxt.setPosition(std::round(dtBtnX + 34.f), std::round(dtBtnY + (dtBtnH - dtb.height) / 2.f - dtb.top));
        window.draw(dtBadgeTxt);

        sf::Text dtChevron(toSfString(stTimelineCalOpen ? "▲" : "▼"), Theme::FontPrimary, Theme::scaleFont(9));
        dtChevron.setFillColor(sf::Color(100, 116, 139));
        sf::FloatRect chB = dtChevron.getLocalBounds();
        dtChevron.setPosition(std::round(dtBtnX + dtBtnW - 18.f - chB.width * 0.5f - chB.left),
                              std::round(dtBtnY + (dtBtnH - chB.height) * 0.5f - chB.top));
        window.draw(dtChevron);

        // Time Ruler: 08:00 to 24:00 (16 hours = 960 mins)
        float rulerY = cardY + 50.f;
        float tlStartX = leftColX + 168.f;
        float tlW = 692.f;
        RoundedRectRenderer::render(window, sf::Vector2f(tlStartX, rulerY), sf::Vector2f(tlW, 22.f), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));

        for (int h = 8; h <= 24; h += 2) {
            float hx = tlStartX + ((h - 8) / 16.f) * tlW;
            char hBuf[8];
            snprintf(hBuf, sizeof(hBuf), "%02d:00", h % 24);
            sf::Text hTxt(hBuf, Theme::FontPrimary, Theme::scaleFont(10));
            hTxt.setStyle(sf::Text::Bold);
            hTxt.setFillColor(sf::Color(100, 116, 139));
            sf::FloatRect hb = hTxt.getLocalBounds();
            hTxt.setPosition(std::min(hx - hb.width / 2.f, tlStartX + tlW - hb.width - 4.f), rulerY + 4.f);
            window.draw(hTxt);
        }

        // Room Lanes: ALL 8 ROOMS (R01..R08) rendered simultaneously!
        float startLaneY = cardY + 76.f;
        float laneH = 54.f;
        float laneGap = 6.f;
        size_t totalLanes = roomList.size();

        for (size_t r = 0; r < totalLanes; ++r) {
            float ly = startLaneY + r * (laneH + laneGap);
            RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 10.f, ly), sf::Vector2f(leftColW - 20.f, laneH), 6.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

            // Room Info (Left column)
            RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 16.f, ly + 8.f), sf::Vector2f(42.f, 18.f), 4.f, sf::Color(224, 242, 254), 1.f, sf::Color(186, 230, 253));
            sf::Text rCode(roomList[r].getMaPhong(), Theme::FontPrimary, Theme::scaleFont(10));
            rCode.setStyle(sf::Text::Bold);
            rCode.setFillColor(sf::Color(2, 132, 199));
            rCode.setPosition(leftColX + 22.f, ly + 10.f);
            window.draw(rCode);

            sf::Text rName(stFitText(roomList[r].getTenPhong(), 11, (tlStartX - 12.f) - (leftColX + 16.f), true), Theme::FontPrimary, Theme::scaleFont(11));
            rName.setStyle(sf::Text::Bold);
            rName.setFillColor(sf::Color(15, 23, 42));
            rName.setPosition(leftColX + 16.f, ly + 30.f);
            window.draw(rName);

            // Divider vertical line
            sf::RectangleShape divV(sf::Vector2f(1.f, laneH - 12.f));
            divV.setPosition(tlStartX - 8.f, ly + 6.f);
            divV.setFillColor(sf::Color(226, 232, 240));
            window.draw(divV);

            // Timeline Track for this room
            RoundedRectRenderer::render(window, sf::Vector2f(tlStartX, ly + 4.f), sf::Vector2f(tlW, laneH - 8.f), 6.f, sf::Color(248, 250, 252));

            // Draw hour guideline ticks inside track
            for (int h = 8; h <= 24; h += 2) {
                float hx = tlStartX + ((h - 8) / 16.f) * tlW;
                sf::RectangleShape tick(sf::Vector2f(1.f, laneH - 8.f));
                tick.setPosition(hx, ly + 4.f);
                tick.setFillColor(sf::Color(241, 245, 249));
                window.draw(tick);
            }

            // Draw showtime blocks on this lane
            for (size_t i = 0; i < showtimeList.size(); ++i) {
                const auto& st = showtimeList[i];
                if (st.getMaPhong() != roomList[r].getMaPhong()) continue;
                if (st.getNgayChieu() != curDateDisplay) continue;

                int sMins = 540;
                if (!stParseTimeToMinutes(st.getGioBatDau(), sMins)) continue;
                int dur = 120;
                auto itD = s_movieDurCache.find(st.getMaPhim());
                if (itD != s_movieDurCache.end()) dur = itD->second;

                float bx = tlStartX + ((sMins - 480) / 960.f) * tlW;
                float bw = std::max(68.f, (dur / 960.f) * tlW);
                float by = ly + 4.f;
                float bh = laneH - 8.f; // 46.f

                bool isSel = (static_cast<int>(i) == selectedShowtimeRowIdx);

                // Block background
                sf::Color bFill = isSel ? sf::Color(2, 132, 199) : sf::Color(238, 246, 255);
                sf::Color bBorder = isSel ? sf::Color(3, 105, 161) : sf::Color(186, 230, 253);
                RoundedRectRenderer::render(window, sf::Vector2f(bx, by), sf::Vector2f(bw, bh), 6.f, bFill, isSel ? 2.f : 1.f, bBorder);

                std::string mTitleStr = st.getMaPhim();
                auto itT = s_movieTitleCache.find(st.getMaPhim());
                if (itT != s_movieTitleCache.end()) mTitleStr = itT->second;

                std::string titleCombined = st.getMaSuatChieu() + " • " + mTitleStr;
                sf::Text mTitle(stFitText(titleCombined, 10, bw - 10.f, true), Theme::FontPrimary, Theme::scaleFont(10));
                mTitle.setStyle(sf::Text::Bold);
                mTitle.setFillColor(isSel ? sf::Color::White : sf::Color(15, 23, 42));
                mTitle.setPosition(bx + 6.f, by + 6.f);
                window.draw(mTitle);

                // Time text
                std::string timeText = st.getGioBatDau() + " - " + st.getGioKetThuc();
                sf::Text tTxt(stFitText(timeText, 9, bw - 10.f, false), Theme::FontPrimary, Theme::scaleFont(9));
                tTxt.setFillColor(isSel ? sf::Color(224, 242, 254) : sf::Color(71, 85, 105));
                tTxt.setPosition(bx + 6.f, by + 24.f);
                window.draw(tTxt);
            }
        }
    }
    else if (showtimeSubTab == 2) {
        // ==========================================
        // SUBTAB 2: LỊCH CHIẾU PHÂN BỔ THEO ĐẦU PHIM (DOUBLED POSTER 84x120 + CLEAN PILLS)
        // ==========================================
        sf::CircleShape lDot(4.f);
        lDot.setFillColor(sf::Color(2, 132, 199));
        lDot.setPosition(leftColX + 20.f, cardY + 18.f);
        window.draw(lDot);

        sf::Text lTitle(toSfString("Lịch Chiếu Phân Bổ Theo Phim"), Theme::FontPrimary, Theme::scaleFont(15));
        lTitle.setStyle(sf::Text::Bold);
        lTitle.setFillColor(sf::Color(15, 23, 42));
        lTitle.setPosition(leftColX + 34.f, cardY + 12.f);
        window.draw(lTitle);

        char cntMBuf[64];
        snprintf(cntMBuf, sizeof(cntMBuf), "%zu Phim đang chiếu", movieList.size());
        float cMBX = leftColX + 34.f + lTitle.getLocalBounds().width + 10.f;
        RoundedRectRenderer::render(window, sf::Vector2f(cMBX, cardY + 13.f), sf::Vector2f(130.f, 22.f), 11.f, sf::Color(224, 242, 254), 1.f, sf::Color(186, 230, 253));
        sf::Text cMBTxt(toSfString(cntMBuf), Theme::FontPrimary, Theme::scaleFont(10));
        cMBTxt.setStyle(sf::Text::Bold);
        cMBTxt.setFillColor(sf::Color(2, 132, 199));
        cMBTxt.setPosition(cMBX + 8.f, cardY + 16.f);
        window.draw(cMBTxt);

        // Movie cards (3 movies per page for doubled poster display)
        int totalMovies = static_cast<int>(movieList.size());
        int moviesPerPage = 3;
        int totalPages = std::max(1, (totalMovies + moviesPerPage - 1) / moviesPerPage);
        if (showtimeCurrentPage >= totalPages) showtimeCurrentPage = totalPages - 1;
        if (showtimeCurrentPage < 0) showtimeCurrentPage = 0;

        int startM = showtimeCurrentPage * moviesPerPage;
        int endM = std::min(startM + moviesPerPage, totalMovies);

        float startCardY = cardY + 48.f;
        float cardBlockH = 154.f;
        float cardGap = 12.f;

        for (int m = startM; m < endM; ++m) {
            float cy = startCardY + (m - startM) * (cardBlockH + cardGap);
            const auto& movie = movieList[m];

            // Card container
            RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 12.f, cy), sf::Vector2f(leftColW - 24.f, cardBlockH), 8.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

            // Poster DOUBLED to 84x120!
            float pX = leftColX + 24.f;
            float pY = cy + 17.f;
            RoundedRectRenderer::render(window, sf::Vector2f(pX, pY), sf::Vector2f(84.f, 120.f), 6.f, sf::Color(226, 232, 240), 1.f, sf::Color(203, 213, 225));
            auto pIt = moviePosterTextures.find(movie.getMaPhim());
            if (pIt != moviePosterTextures.end() && pIt->second) {
                sf::Sprite spr(*pIt->second);
                sf::Vector2u tsz = pIt->second->getSize();
                if (tsz.x > 0 && tsz.y > 0) {
                    spr.setScale(84.f / static_cast<float>(tsz.x), 120.f / static_cast<float>(tsz.y));
                    spr.setPosition(pX, pY);
                    window.draw(spr);
                }
            }

            // Movie title
            sf::Text mTitle(toSfString(movie.getTenPhim()), Theme::FontPrimary, Theme::scaleFont(14));
            mTitle.setStyle(sf::Text::Bold);
            mTitle.setFillColor(sf::Color(15, 23, 42));
            mTitle.setPosition(pX + 96.f, cy + 18.f);
            window.draw(mTitle);

            // Genre & duration
            std::string mGenre = "Tình Cảm";
            auto itG = s_genreCache.find(movie.getMaPhim());
            if (itG != s_genreCache.end()) mGenre = itG->second;
            sf::Text mSub(toSfString(mGenre + " • " + std::to_string(movie.getThoiLuong()) + " phút"), Theme::FontSecondary, Theme::scaleFont(11));
            mSub.setFillColor(sf::Color(100, 116, 139));
            mSub.setPosition(pX + 96.f, cy + 42.f);
            window.draw(mSub);

            // Quick "+ Thêm suất" button on top-right of movie card
            float addBtnX = leftColX + leftColW - 146.f;
            float addBtnY = cy + 18.f;
            float addBtnW = 120.f;
            float addBtnH = 28.f;
            RoundedRectRenderer::render(window, sf::Vector2f(addBtnX, addBtnY), sf::Vector2f(addBtnW, addBtnH), 6.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
            sf::Text addBtnTxt(toSfString("+ Thêm suất"), Theme::FontPrimary, Theme::scaleFont(11));
            addBtnTxt.setStyle(sf::Text::Bold);
            addBtnTxt.setFillColor(sf::Color(2, 132, 199));
            sf::FloatRect abB = addBtnTxt.getLocalBounds();
            addBtnTxt.setPosition(std::round(addBtnX + (addBtnW - abB.width) / 2.f - abB.left), std::round(addBtnY + (addBtnH - abB.height) / 2.f - abB.top));
            window.draw(addBtnTxt);

            // Row of showtime pills (Requirement: "chỉ hiện giờ mỗi phim - phòng chiếu")
            float pillStartX = pX + 96.f;
            float pillY = cy + 86.f;
            float pillW = 136.f;
            float pillH = 42.f;
            float pillGap = 10.f;

            int pIdx = 0;
            int totalStForMovie = 0;
            for (size_t i = 0; i < showtimeList.size(); ++i) {
                const auto& st = showtimeList[i];
                if (st.getMaPhim() != movie.getMaPhim()) continue;
                if (!stDateFilterVal.empty() && st.getNgayChieu() != stDateFilterVal) continue;
                totalStForMovie++;

                if (pIdx < 5) {
                    float px = pillStartX + pIdx * (pillW + pillGap);
                    bool isSel = (static_cast<int>(i) == selectedShowtimeRowIdx);

                    RoundedRectRenderer::render(window, sf::Vector2f(px, pillY), sf::Vector2f(pillW, pillH), 6.f,
                                                isSel ? sf::Color(2, 132, 199) : sf::Color(248, 250, 252),
                                                1.f, isSel ? sf::Color(3, 105, 161) : sf::Color(226, 232, 240));

                    // Line 1: Show hours only (e.g. 09:00 - 11:07)
                    std::string timeRange = st.getGioBatDau() + " - " + st.getGioKetThuc();
                    sf::Text tTxt(timeRange, Theme::FontPrimary, Theme::scaleFont(11));
                    tTxt.setStyle(sf::Text::Bold);
                    tTxt.setFillColor(isSel ? sf::Color::White : sf::Color(15, 23, 42));
                    tTxt.setPosition(px + 8.f, pillY + 5.f);
                    window.draw(tTxt);

                    pIdx++;
                }
            }

            if (totalStForMovie == 0) {
                sf::Text noSt(toSfString("Chưa có suất chiếu nào được xếp cho phim này"), Theme::FontSecondary, Theme::scaleFont(11));
                noSt.setFillColor(sf::Color(148, 163, 184));
                noSt.setPosition(pillStartX, pillY + 12.f);
                window.draw(noSt);
            }
        }

        // Pagination for SubTab 2
        float footPagingY = cardY + cardH - 36.f;

        float btnSz = 28.f;
        float btnGap = 6.f;
        float totalPagingW = (totalPages + 2) * btnSz + (totalPages + 1) * btnGap;
        float pgX = leftColX + leftColW - 20.f - totalPagingW;

        // Prev Button '<'
        RoundedRectRenderer::render(window, sf::Vector2f(pgX, footPagingY), sf::Vector2f(btnSz, btnSz), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
        sf::Text prevTxt("<", Theme::FontPrimary, Theme::scaleFont(12));
        prevTxt.setStyle(sf::Text::Bold);
        prevTxt.setFillColor(sf::Color(100, 116, 139));
        prevTxt.setPosition(pgX + 9.f, footPagingY + 4.f);
        window.draw(prevTxt);

        for (int p = 0; p < totalPages; ++p) {
            float pbX = pgX + (p + 1) * (btnSz + btnGap);
            bool isCurP = (p == showtimeCurrentPage);
            RoundedRectRenderer::render(window, sf::Vector2f(pbX, footPagingY), sf::Vector2f(btnSz, btnSz), 6.f,
                                        isCurP ? sf::Color(2, 132, 199) : sf::Color::White,
                                        1.f, isCurP ? sf::Color(2, 132, 199) : sf::Color(226, 232, 240));
            sf::Text pNum(std::to_string(p + 1), Theme::FontPrimary, Theme::scaleFont(11));
            pNum.setStyle(sf::Text::Bold);
            pNum.setFillColor(isCurP ? sf::Color::White : sf::Color(71, 85, 105));
            pNum.setPosition(pbX + (p >= 9 ? 6.f : 9.f), footPagingY + 4.f);
            window.draw(pNum);
        }

        // Next Button '>'
        float nextBtnX = pgX + (totalPages + 1) * (btnSz + btnGap);
        RoundedRectRenderer::render(window, sf::Vector2f(nextBtnX, footPagingY), sf::Vector2f(btnSz, btnSz), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
        sf::Text nextTxt(">", Theme::FontPrimary, Theme::scaleFont(12));
        nextTxt.setStyle(sf::Text::Bold);
        nextTxt.setFillColor(sf::Color(100, 116, 139));
        nextTxt.setPosition(nextBtnX + 9.f, footPagingY + 4.f);
        window.draw(nextTxt);
    }

    // ==========================================
    // RIGHT CARD: Chi Tiết & Xếp Lịch Suất Chiếu
    // ==========================================
    RoundedRectRenderer::render(window, sf::Vector2f(rightColX, cardY), sf::Vector2f(rightColW, cardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    sf::CircleShape rightCardDot(4.f);
    rightCardDot.setFillColor(sf::Color(2, 132, 199));
    rightCardDot.setPosition(rightColX + 20.f, cardY + 18.f);
    window.draw(rightCardDot);

    sf::Text rTitle;
    rTitle.setFont(Theme::FontPrimary);
    rTitle.setCharacterSize(Theme::scaleFont(16));
    rTitle.setStyle(sf::Text::Bold);
    rTitle.setFillColor(sf::Color(15, 23, 42));
    rTitle.setString(toSfString("Chi Tiết & Xếp Lịch Suất Chiếu"));
    rTitle.setPosition(rightColX + 34.f, cardY + 12.f);
    window.draw(rTitle);

    // Current Selection Pill
    bool isEditMode = (selectedShowtimeRowIdx >= 0 && selectedShowtimeRowIdx < static_cast<int>(showtimeList.size()));
    std::string curSelCode = isEditMode
                             ? ("Đang sửa: " + showtimeList[selectedShowtimeRowIdx].getMaSuatChieu())
                             : "+ Tạo suất mới";
    sf::Color badgeBg = isEditMode ? sf::Color(240, 249, 255) : sf::Color(236, 253, 245);
    sf::Color badgeBorder = isEditMode ? sf::Color(186, 230, 253) : sf::Color(167, 243, 208);
    sf::Color badgeText = isEditMode ? sf::Color(2, 132, 199) : sf::Color(22, 163, 74);

    RoundedRectRenderer::render(window, sf::Vector2f(rightColX + rightColW - 140.f, cardY + 14.f), sf::Vector2f(120.f, 24.f), 12.f, badgeBg, 1.f, badgeBorder);
    sf::Text curSelTxt(toSfString(curSelCode), Theme::FontPrimary, Theme::scaleFont(11));
    curSelTxt.setStyle(sf::Text::Bold);
    curSelTxt.setFillColor(badgeText);
    sf::FloatRect csB = curSelTxt.getLocalBounds();
    curSelTxt.setPosition(std::round(rightColX + rightColW - 140.f + (120.f - csB.width) / 2.f - csB.left), std::round(cardY + 14.f + (24.f - csB.height) / 2.f - csB.top));
    window.draw(curSelTxt);

    // Form Field 1: CHỌN PHIM CHIẾU *
    float formX = rightColX + 20.f;
    float formW = rightColW - 40.f;

    sf::Text lblMovie(toSfString("CHỌN PHIM CHIẾU *"), Theme::FontPrimary, Theme::scaleFont(11));
    lblMovie.setStyle(sf::Text::Bold);
    lblMovie.setFillColor(sf::Color(71, 85, 105));
    lblMovie.setPosition(formX, ST_FORM_MOVIE_LBL_Y);
    window.draw(lblMovie);

    if (stMovieDropdown) stMovieDropdown->draw(window);

    int activeMovieIdx = -1;
    if (stMovieDropdown && !stFilteredMovieIndices.empty()) {
        int dropSel = stMovieDropdown->getSelectedIndex();
        if (dropSel >= 0 && dropSel < static_cast<int>(stFilteredMovieIndices.size())) {
            activeMovieIdx = stFilteredMovieIndices[dropSel];
            stFormMovieIdx = activeMovieIdx;
        } else {
            stFormMovieIdx = -1;
        }
    }
    bool hasSelectedMovie = (!movieList.empty() && activeMovieIdx >= 0 && activeMovieIdx < static_cast<int>(movieList.size()));
    int curDur = hasSelectedMovie ? movieList[activeMovieIdx].getThoiLuong() : 0;

    // Form Field 2: PHÒNG CHIẾU VẬN HÀNH *
    sf::Text lblRoom(toSfString("PHÒNG CHIẾU VẬN HÀNH *"), Theme::FontPrimary, Theme::scaleFont(11));
    lblRoom.setStyle(sf::Text::Bold);
    lblRoom.setFillColor(sf::Color(71, 85, 105));
    lblRoom.setPosition(formX, ST_FORM_ROOM_LBL_Y);
    window.draw(lblRoom);

    if (stRoomFormDropdown) stRoomFormDropdown->draw(window);

    // Form Field 3: Row: NGÀY CHIẾU * & GIỜ BẮT ĐẦU *
    float halfFormW = (formW - 14.f) / 2.f;
    sf::Text lblDate(toSfString("NGÀY CHIẾU *"), Theme::FontPrimary, Theme::scaleFont(11));
    lblDate.setStyle(sf::Text::Bold);
    lblDate.setFillColor(sf::Color(71, 85, 105));
    lblDate.setPosition(formX, ST_FORM_DATE_LBL_Y);
    window.draw(lblDate);

    sf::Text lblTime(toSfString("GIỜ BẮT ĐẦU *"), Theme::FontPrimary, Theme::scaleFont(11));
    lblTime.setStyle(sf::Text::Bold);
    lblTime.setFillColor(sf::Color(71, 85, 105));
    lblTime.setPosition(formX + halfFormW + 14.f, ST_FORM_DATE_LBL_Y);
    window.draw(lblTime);

    if (inputStDate) inputStDate->draw(window);
    if (inputStTime) inputStTime->draw(window);

    // Form Field 4: Estimated Finish Time Card (NO cleaning time, clean and aligned)
    float estY = ST_FORM_EST_Y;
    RoundedRectRenderer::render(window, sf::Vector2f(formX, estY), sf::Vector2f(formW, ST_FORM_EST_H), 10.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));

    sf::Text estLbl(toSfString("GIỜ KẾT THÚC DỰ KIẾN"), Theme::FontPrimary, Theme::scaleFont(11));
    estLbl.setStyle(sf::Text::Bold);
    estLbl.setFillColor(sf::Color(100, 116, 139));
    estLbl.setPosition(formX + 16.f, estY + 14.f);
    window.draw(estLbl);

    // Only compute & display finish time when BOTH a valid movie and a valid start time are provided
    std::string sTimeStr = inputStTime ? inputStTime->getText() : "";
    int sMins = 0;
    bool hasValidStart = (!sTimeStr.empty() && stParseTimeToMinutes(sTimeStr, sMins));
    if (hasSelectedMovie && curDur > 0 && hasValidStart) {
        int totalM = sMins + curDur;
        int dayOffset = totalM / 1440;
        int eH = (totalM / 60) % 24;
        int eM = totalM % 60;
        std::string periodStr = (eH >= 12 && eH < 18) ? "Chiều" : ((eH >= 18) ? "Tối" : ((eH >= 11) ? "Trưa" : "Sáng"));
        char timeFinBuf[64];
        if (dayOffset > 0) {
            std::string curDateStr = inputStDate ? inputStDate->getText() : "";
            int dd = 0, mm = 0, yy = 0;
            if (DateFormat::parseDate(curDateStr, dd, mm, yy)) {
                std::string nextDate = stAddDays(DateFormat::normalizeDate(curDateStr), dayOffset);
                snprintf(timeFinBuf, sizeof(timeFinBuf), "%02d:%02d:00  %s (+%d ngày: %s)", eH, eM, periodStr.c_str(), dayOffset, nextDate.c_str());
            } else {
                snprintf(timeFinBuf, sizeof(timeFinBuf), "%02d:%02d:00  %s (+%d ngày)", eH, eM, periodStr.c_str(), dayOffset);
            }
        } else {
            snprintf(timeFinBuf, sizeof(timeFinBuf), "%02d:%02d:00  %s", eH, eM, periodStr.c_str());
        }

        unsigned int estFontSz = (dayOffset > 0) ? Theme::scaleFont(15) : Theme::scaleFont(18);
        sf::Text estTime(stFitText(timeFinBuf, (dayOffset > 0) ? 15 : 18, formW - 64.f, true), Theme::FontPrimary, estFontSz);
        estTime.setStyle(sf::Text::Bold);
        estTime.setFillColor(sf::Color(2, 132, 199));
        sf::FloatRect etB = estTime.getLocalBounds();
        estTime.setPosition(std::round(formX + 16.f), std::round(estY + 56.f - etB.height * 0.5f - etB.top));
        window.draw(estTime);
    }

    // Hourglass icon (vertically centered inside est card)
    float hgMidY = estY + ST_FORM_EST_H * 0.5f;
    sf::ConvexShape hgTop(3);
    hgTop.setPoint(0, sf::Vector2f(formX + formW - 36.f, hgMidY - 14.f));
    hgTop.setPoint(1, sf::Vector2f(formX + formW - 18.f, hgMidY - 14.f));
    hgTop.setPoint(2, sf::Vector2f(formX + formW - 27.f, hgMidY));
    hgTop.setFillColor(sf::Color(2, 132, 199));
    window.draw(hgTop);
    sf::ConvexShape hgBot(3);
    hgBot.setPoint(0, sf::Vector2f(formX + formW - 27.f, hgMidY));
    hgBot.setPoint(1, sf::Vector2f(formX + formW - 18.f, hgMidY + 14.f));
    hgBot.setPoint(2, sf::Vector2f(formX + formW - 36.f, hgMidY + 14.f));
    hgBot.setFillColor(sf::Color(2, 132, 199));
    window.draw(hgBot);

    // Form Action Buttons
    if (btnStSave) btnStSave->draw(window);
    if (btnStCreate) btnStCreate->draw(window);
    if (btnStDelete) btnStDelete->draw(window);
    if (btnStReset) btnStReset->draw(window);

    // ==========================================
    // 7. FOOTER: 4 KPI CARDS (ĐỔI NGUYÊN Ô THÀNH MÀU CHUYÊN ĐỀ RIÊNG, KHÔNG DÙNG CHẤM MÀU)
    // ==========================================
    float kpiY = ST_KPI_Y;
    float kpiH = 70.f;
    float kpiGap = 16.f;
    float kpiTotalW = 1420.f;
    float kpiCardW = (kpiTotalW - 3 * kpiGap) / 4.f; // 343.f

    // Card 1: Tổng Suất Chiếu (Soft Sky Blue)
    float c1X = leftColX;
    RoundedRectRenderer::render(window, sf::Vector2f(c1X, kpiY), sf::Vector2f(kpiCardW, kpiH), 12.f,
                                sf::Color(238, 246, 255), 1.5f, sf::Color(186, 230, 253));

    sf::Text c1Lbl(toSfString("TỔNG SUẤT CHIẾU"), Theme::FontSecondary, Theme::scaleFont(10));
    c1Lbl.setStyle(sf::Text::Bold); c1Lbl.setFillColor(sf::Color(2, 132, 199));
    c1Lbl.setPosition(c1X + 20.f, kpiY + 11.f);
    window.draw(c1Lbl);

    char c1ValBuf[64];
    snprintf(c1ValBuf, sizeof(c1ValBuf), "%02zu suất / %zu phòng", showtimeList.size(), roomList.size());
    sf::Text c1Val(toSfString(c1ValBuf), Theme::FontPrimary, Theme::scaleFont(15));
    c1Val.setStyle(sf::Text::Bold); c1Val.setFillColor(sf::Color(12, 74, 110));
    c1Val.setPosition(c1X + 20.f, kpiY + 27.f);
    window.draw(c1Val);

    // Card 2: Phòng Đang Hoạt Động (Soft Emerald Green)
    float c2X = c1X + kpiCardW + kpiGap;
    RoundedRectRenderer::render(window, sf::Vector2f(c2X, kpiY), sf::Vector2f(kpiCardW, kpiH), 12.f,
                                sf::Color(236, 253, 245), 1.5f, sf::Color(167, 243, 208));

    sf::Text c2Lbl(toSfString("PHÒNG ĐANG CHIẾU"), Theme::FontSecondary, Theme::scaleFont(10));
    c2Lbl.setStyle(sf::Text::Bold); c2Lbl.setFillColor(sf::Color(5, 150, 105));
    c2Lbl.setPosition(c2X + 20.f, kpiY + 11.f);
    window.draw(c2Lbl);

    char c2ValBuf[64];
    snprintf(c2ValBuf, sizeof(c2ValBuf), "%zu/%zu phòng hoạt động", roomList.size(), roomList.size());
    sf::Text c2Val(toSfString(c2ValBuf), Theme::FontPrimary, Theme::scaleFont(15));
    c2Val.setStyle(sf::Text::Bold); c2Val.setFillColor(sf::Color(6, 78, 59));
    c2Val.setPosition(c2X + 20.f, kpiY + 27.f);
    window.draw(c2Val);

    // Card 3: Phim Chiếu Nhiều Nhất (Soft Rose / Pink)
    float c3X = c2X + kpiCardW + kpiGap;
    RoundedRectRenderer::render(window, sf::Vector2f(c3X, kpiY), sf::Vector2f(kpiCardW, kpiH), 12.f,
                                sf::Color(253, 242, 248), 1.5f, sf::Color(251, 207, 232));

    sf::Text c3Lbl(toSfString("PHIM CHIẾU NHIỀU NHẤT"), Theme::FontSecondary, Theme::scaleFont(10));
    c3Lbl.setStyle(sf::Text::Bold); c3Lbl.setFillColor(sf::Color(219, 39, 119));
    c3Lbl.setPosition(c3X + 20.f, kpiY + 11.f);
    window.draw(c3Lbl);

    std::map<std::string, int> movieCounts;
    for (const auto& s : showtimeList) movieCounts[s.getMaPhim()]++;
    std::string topMovieId = !movieList.empty() ? movieList[0].getMaPhim() : "";
    int maxMCount = 0;
    for (const auto& pair : movieCounts) {
        if (pair.second > maxMCount) { maxMCount = pair.second; topMovieId = pair.first; }
    }
    std::string topMovieName = "Lật Mặt 7";
    for (const auto& m : movieList) { if (m.getMaPhim() == topMovieId) { topMovieName = m.getTenPhim(); break; } }
    char c3ValBuf[64];
    snprintf(c3ValBuf, sizeof(c3ValBuf), "%s (%d suất)", topMovieName.c_str(), maxMCount);
    sf::Text c3Val(toSfString(c3ValBuf), Theme::FontPrimary, Theme::scaleFont(15));
    c3Val.setStyle(sf::Text::Bold); c3Val.setFillColor(sf::Color(131, 24, 67));
    c3Val.setPosition(c3X + 20.f, kpiY + 27.f);
    window.draw(c3Val);

    // Card 4: Khung Giờ Vàng (Soft Warm Amber)
    float c4X = c3X + kpiCardW + kpiGap;
    RoundedRectRenderer::render(window, sf::Vector2f(c4X, kpiY), sf::Vector2f(kpiCardW, kpiH), 12.f,
                                sf::Color(254, 243, 199), 1.5f, sf::Color(253, 230, 138));

    sf::Text c4Lbl(toSfString("KHUNG GIỜ VÀNG"), Theme::FontSecondary, Theme::scaleFont(10));
    c4Lbl.setStyle(sf::Text::Bold); c4Lbl.setFillColor(sf::Color(217, 119, 6));
    c4Lbl.setPosition(c4X + 20.f, kpiY + 11.f);
    window.draw(c4Lbl);

    sf::Text c4Val(toSfString("18:00 - 21:00"), Theme::FontPrimary, Theme::scaleFont(15));
    c4Val.setStyle(sf::Text::Bold); c4Val.setFillColor(sf::Color(120, 53, 15));
    c4Val.setPosition(c4X + 20.f, kpiY + 27.f);
    window.draw(c4Val);

    // Interactive Calendar Date Picker Popup for Timeline (matching Staff CRM calendar style)
    if (showtimeSubTab == 1 && stTimelineCalOpen) {
        auto drawCalCentered = [&](const std::string& str, float cx, float cy, unsigned int sz, sf::Color col, bool bold = false) {
            sf::Text t(toSfString(str), Theme::FontPrimary, Theme::scaleFont(sz));
            if (bold) t.setStyle(sf::Text::Bold);
            t.setFillColor(col);
            sf::FloatRect b = t.getLocalBounds();
            t.setPosition(std::round(cx - b.width * 0.5f - b.left), std::round(cy - b.height * 0.5f - b.top));
            window.draw(t);
        };

        float popW = 292.f;
        float popH = 304.f;
        float popX = leftColX + leftColW - 20.f - popW;
        float popY = cardY + 42.f;

        RoundedRectRenderer::render(window, sf::Vector2f(popX, popY), sf::Vector2f(popW, popH), 12.f, sf::Color::White, 1.5f, sf::Color(148, 163, 184));

        // Header: <  Tháng M / YYYY  >
        RoundedRectRenderer::render(window, sf::Vector2f(popX + 12.f, popY + 12.f), sf::Vector2f(30.f, 28.f), 6.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
        drawCalCentered("<", popX + 27.f, popY + 26.f, 14, sf::Color(51, 65, 85), true);

        std::string monthHdr = "Tháng " + std::to_string(stTimelineCalMonth) + " / " + std::to_string(stTimelineCalYear);
        drawCalCentered(monthHdr, popX + popW * 0.5f, popY + 26.f, 14, sf::Color(15, 23, 42), true);

        RoundedRectRenderer::render(window, sf::Vector2f(popX + popW - 42.f, popY + 12.f), sf::Vector2f(30.f, 28.f), 6.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
        drawCalCentered(">", popX + popW - 27.f, popY + 26.f, 14, sf::Color(51, 65, 85), true);

        // Day of week header
        const char* dowLabels[7] = {"T2", "T3", "T4", "T5", "T6", "T7", "CN"};
        float gridX = popX + 12.f;
        float cellW = 38.f;
        for (int c = 0; c < 7; ++c) {
            drawCalCentered(dowLabels[c], gridX + static_cast<float>(c) * cellW + cellW * 0.5f, popY + 58.f, 12, sf::Color(100, 116, 139), true);
        }

        // Compute days grid
        std::tm firstDay{};
        firstDay.tm_year = stTimelineCalYear - 1900;
        firstDay.tm_mon = stTimelineCalMonth - 1;
        firstDay.tm_mday = 1;
        firstDay.tm_hour = 12;
        std::mktime(&firstDay);
        int mondayOffset = (firstDay.tm_wday + 6) % 7;
        int totalDays = stDaysInMonth(stTimelineCalMonth, stTimelineCalYear);

        int td = 1, tmM = 1, ty = 2026;
        DateFormat::parseDate(stTodayStr(), td, tmM, ty);
        int selD = 0, selM = 0, selY = 0;
        DateFormat::parseDate(showtimeTimelineDate, selD, selM, selY);

        sf::Vector2f mPos = window.mapPixelToCoords(sf::Mouse::getPosition(window));
        float gridY = popY + 78.f;
        float cellH = 30.f;
        for (int d = 1; d <= totalDays; ++d) {
            int slot = mondayOffset + (d - 1);
            int col = slot % 7;
            int row = slot / 7;
            float cx = gridX + static_cast<float>(col) * cellW;
            float cy = gridY + static_cast<float>(row) * cellH;

            bool isSelected = (d == selD && stTimelineCalMonth == selM && stTimelineCalYear == selY);
            bool isToday = (d == td && stTimelineCalMonth == tmM && stTimelineCalYear == ty);
            bool isHov = (mPos.x >= cx && mPos.x <= cx + cellW - 2.f && mPos.y >= cy && mPos.y <= cy + cellH - 2.f);

            sf::Color bg = sf::Color::Transparent;
            sf::Color border = sf::Color::Transparent;
            sf::Color txtCol = sf::Color(30, 41, 59);
            if (isSelected) {
                bg = sf::Color(2, 132, 199);
                txtCol = sf::Color::White;
            } else if (isToday) {
                bg = sf::Color(240, 249, 255);
                border = sf::Color(186, 230, 253);
                txtCol = sf::Color(2, 132, 199);
            } else if (isHov) {
                bg = sf::Color(241, 245, 249);
            }
            if (bg != sf::Color::Transparent || border != sf::Color::Transparent) {
                RoundedRectRenderer::render(window, sf::Vector2f(cx, cy), sf::Vector2f(cellW - 2.f, cellH - 2.f), 6.f, bg, (border != sf::Color::Transparent ? 1.f : 0.f), border);
            }
            drawCalCentered(std::to_string(d), cx + (cellW - 2.f) * 0.5f, cy + (cellH - 2.f) * 0.5f, 12, txtCol, isSelected || isToday);
        }

        // Footer buttons: "Hôm nay" and "Đóng"
        float footY = popY + popH - 38.f;
        RoundedRectRenderer::render(window, sf::Vector2f(popX + 14.f, footY), sf::Vector2f(96.f, 28.f), 6.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
        drawCalCentered("Hôm nay", popX + 62.f, footY + 14.f, 12, sf::Color(2, 132, 199), true);

        RoundedRectRenderer::render(window, sf::Vector2f(popX + popW - 86.f, footY), sf::Vector2f(72.f, 28.f), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
        drawCalCentered("Đóng", popX + popW - 50.f, footY + 14.f, 12, sf::Color(71, 85, 105), true);
    }
}
} // namespace UI