#include "../../include/UI/CinemaUIApp.h"
#include "../../include/ActivityLog.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <map>
#include <set>
#include <atomic>
#include <chrono>
#include <sqlite3.h>

namespace UI {

std::string removeVietnameseDiacritics(const std::string& str);

static std::string getTodayDateStr() {
    std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%d/%m/%Y", std::localtime(&t));
    return std::string(buf);
}

static std::string formatVND(double amount) {
    long long val = static_cast<long long>(std::round(amount));
    if (val < 0) val = 0;
    return formatNumberDots(val) + " VNĐ";
}

static std::string formatShortPrice(double amount) {
    long long val = static_cast<long long>(std::round(amount));
    if (val < 0) val = 0;
    return formatNumberDots(val) + "đ";
}

static double parseDigitsToDouble(const std::string& str) {
    std::string digits;
    for (char c : str) {
        if (c >= '0' && c <= '9') digits.push_back(c);
    }
    if (digits.empty()) return 0.0;
    try {
        return std::stod(digits);
    } catch (...) {
        return 0.0;
    }
}

static std::string getRealTimeTodayStr() {
    std::time_t tNow = std::time(nullptr);
    std::tm tmNow;
#ifdef _WIN32
    localtime_s(&tmNow, &tNow);
#else
    localtime_r(&tNow, &tmNow);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%d/%m/%Y", &tmNow);
    return std::string(buf);
}

static std::string getDayOfWeekNameVN(const std::string& dmy) {
    int d = 0, m = 0, y = 0;
    if (std::sscanf(dmy.c_str(), "%d/%d/%d", &d, &m, &y) == 3 && d > 0 && m > 0 && y > 1900) {
        std::tm timeIn = {};
        timeIn.tm_year = y - 1900;
        timeIn.tm_mon = m - 1;
        timeIn.tm_mday = d;
        timeIn.tm_hour = 12;
        std::mktime(&timeIn);
        const char* wdays[] = {
            "Chủ Nhật", "Thứ Hai", "Thứ Ba", "Thứ Tư", "Thứ Năm", "Thứ Sáu", "Thứ Bảy"
        };
        int w = (timeIn.tm_wday >= 0 && timeIn.tm_wday < 7) ? timeIn.tm_wday : 0;
        return wdays[w];
    }
    return "Thứ Bảy";
}

// Parse DD/MM/YYYY and return short pill label e.g. "Hôm nay, 22/11" or "Chủ Nhật, 22/11"
static std::string formatDatePillLabel(const std::string& dmy, int indexInList) {
    (void)indexInList;
    int d = 0, m = 0, y = 0;
    if (std::sscanf(dmy.c_str(), "%d/%d/%d", &d, &m, &y) == 3 && d > 0 && m > 0 && y > 1900) {
        char dmBuf[16];
        std::snprintf(dmBuf, sizeof(dmBuf), "%02d/%02d", d, m);
        std::string todayReal = getRealTimeTodayStr();
        if (dmy == todayReal) {
            return std::string("Hôm nay, ") + dmBuf;
        }
        std::string wName = getDayOfWeekNameVN(dmy);
        return wName + ", " + dmBuf;
    }
    return dmy;
}

int CinemaUIApp::getPosRemainingSeats(const std::string& maSuatChieu) const {
    if (maSuatChieu.empty()) return 0;
    std::string roomId = "";
    for (const auto& st : showtimeList) {
        if (st.getMaSuatChieu() == maSuatChieu) {
            roomId = st.getMaPhong();
            break;
        }
    }
    if (roomId.empty()) roomId = "R01";

    int totalSeatsInRoom = 0;
    for (const auto& s : allSeats) {
        if (s.getMaPhong() == roomId) {
            bool typeActive = true;
            for (const auto& st : seatTypeList) {
                if (st.tenLoai == s.getLoaiGhe()) {
                    typeActive = st.kichHoatBan;
                    break;
                }
            }
            if (typeActive) totalSeatsInRoom++;
        }
    }
    if (totalSeatsInRoom == 0) {
        for (const auto& rm : roomList) {
            if (rm.getMaPhong() == roomId) {
                totalSeatsInRoom = rm.getSucChua();
                break;
            }
        }
    }
    if (totalSeatsInRoom <= 0) totalSeatsInRoom = 64;

    std::set<std::string> bookedSet;
    sqlite3* dbPtr = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbPtr) == SQLITE_OK) {
        std::string q1 = "SELECT maGhe FROM tickets WHERE maSuatChieu='" + maSuatChieu + "';";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(dbPtr, q1.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* g = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                if (g && g[0] != '\0') bookedSet.insert(g);
            }
            sqlite3_finalize(stmt);
        }

        std::string q2 = "SELECT maGhe FROM seat_status WHERE maSuatChieu='" + maSuatChieu + "' AND trangThai='DaDat';";
        if (sqlite3_prepare_v2(dbPtr, q2.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* g = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                if (g && g[0] != '\0') bookedSet.insert(g);
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(dbPtr);
    }

    int rem = totalSeatsInRoom - static_cast<int>(bookedSet.size());
    if (rem < 0) rem = 0;
    return rem;
}

static bool isPosFnbAvailable(const FoodAndBeverage& item) {
    std::string st = item.getTrangThaiKinhDoanh();
    return (st != "NgungBan" && st != "Ngưng bán" && st != "HetHang");
}

static bool validatePosPromoEligibility(const std::string& startD, const std::string& endD,
                                        const std::string& phamVi, const std::string& currentMovieId,
                                        int todayKey, std::string& outErr) {
    int sKey = DateFormat::dateKey(startD);
    int eKey = DateFormat::dateKey(endD);
    if (sKey > 0 && eKey > 0 && sKey > eKey) {
        outErr = "Chương trình khuyến mãi có khoảng thời gian không hợp lệ.";
        return false;
    }
    if (sKey > 0 && todayKey < sKey) {
        outErr = "Mã khuyến mãi chưa đến thời gian áp dụng (bắt đầu từ " + startD + ").";
        return false;
    }
    if (eKey > 0 && todayKey > eKey) {
        outErr = "Mã khuyến mãi đã hết hạn áp dụng (HSD: " + endD + ").";
        return false;
    }
    if (!phamVi.empty() && phamVi != "All" && !currentMovieId.empty() && phamVi != currentMovieId) {
        outErr = "Mã khuyến mãi chỉ áp dụng cho phim " + phamVi + ", không áp dụng cho phim của suất chiếu hiện tại.";
        return false;
    }
    return true;
}

bool CinemaUIApp::ensureStaffHasOpenShiftForPos(std::string& outShiftId, bool showPopup) {
    outShiftId.clear();
    if (currentUserId.empty()) {
        currentShiftId.clear();
        shiftIsClosed = true;
        if (showPopup && confirmPopup) {
            confirmPopup->show(
                "CHƯA MỞ CA LÀM VIỆC",
                "Không xác định được tài khoản nhân viên đang đăng nhập.\nVui lòng đăng nhập lại và mở ca trước khi bán vé.",
                ButtonStyle::Danger,
                "Đóng",
                ""
            );
        }
        return false;
    }

    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
        sqlite3_stmt* shStmt = nullptr;
        const char* qActiveShift =
            "SELECT maCa FROM shift_managements "
            "WHERE maNhanVien = ? AND trangThai = 'DangLam' "
            "  AND COALESCE(daKhoaBaoCao, 'false') NOT IN ('true', '1') "
            "ORDER BY maCa DESC LIMIT 1;";
        if (sqlite3_prepare_v2(dbConn, qActiveShift, -1, &shStmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(shStmt, 1, currentUserId.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(shStmt) == SQLITE_ROW) {
                const char* cCa = reinterpret_cast<const char*>(sqlite3_column_text(shStmt, 0));
                if (cCa && cCa[0] != '\0') outShiftId = cCa;
            }
            sqlite3_finalize(shStmt);
        }
        sqlite3_close(dbConn);
    } else if (dbConn) {
        sqlite3_close(dbConn);
    }

    if (!outShiftId.empty()) {
        currentShiftId = outShiftId;
        shiftIsClosed = false;
        return true;
    }

    currentShiftId.clear();
    shiftIsClosed = true;
    if (showPopup && confirmPopup) {
        confirmPopup->show(
            "CHƯA MỞ CA LÀM VIỆC",
            "Bạn chưa có ca làm việc đang mở hoặc ca hiện tại đã được chốt/khóa.\nVui lòng vào mục 'Chốt ca & Báo cáo' để mở ca trước khi bán vé.",
            ButtonStyle::Danger,
            "Đóng",
            ""
        );
    }
    return false;
}

void CinemaUIApp::recalculatePosTotals() {
    posSeatTotal = 0.0;
    for (const auto& code : selectedSeatCodes) {
        const auto seatPrice = currentSeatPricesById.find(code);
        if (seatPrice != currentSeatPricesById.end()) posSeatTotal += seatPrice->second;
    }

    posFnbTotal = 0.0;
    for (const auto& item : posSelectedFnb) {
        posFnbTotal += item.second;
    }

    double subTotal = posSeatTotal + posFnbTotal;

    // 1. Points redemption discount (project rule in Ticket.cpp & Invoice.cpp: 1 point = 100 VND)
    if (posMemberId.empty() || posMemberPoints <= 0) {
        posRedeemedPoints = 0;
        posPointsDiscount = 0.0;
    } else {
        int maxPtsByOrder = static_cast<int>(subTotal / 100.0);
        int maxAllowed = std::min(posMemberPoints, maxPtsByOrder);
        if (posRedeemedPoints > maxAllowed) posRedeemedPoints = std::max(0, maxAllowed);
        if (posRedeemedPoints < 0) posRedeemedPoints = 0;
        posPointsDiscount = static_cast<double>(posRedeemedPoints) * 100.0;
        if (posPointsDiscount > subTotal) posPointsDiscount = subTotal;
    }

    double totalAfterPoints = std::max(0.0, subTotal - posPointsDiscount);
    posDiscountAmount = 0.0;

    // 2. Voucher discount applied on totalAfterPoints (matching Invoice.cpp)
    if (posVoucherApplied && !posVoucherCode.empty() && totalAfterPoints > 0.0) {
        std::string upperCode = posVoucherCode;
        std::transform(upperCode.begin(), upperCode.end(), upperCode.begin(), ::toupper);
        int todayKey = DateFormat::dateKey(getRealTimeTodayStr());

        bool matchedSql = false;
        std::string errUnused;
        for (const auto& pr : promoList) {
            std::string c = pr.getMaCode();
            std::string id = pr.getMaKhuyenMai();
            std::transform(c.begin(), c.end(), c.begin(), ::toupper);
            std::transform(id.begin(), id.end(), id.begin(), ::toupper);
            if (upperCode == c || upperCode == id) {
                if (validatePosPromoEligibility(pr.getNgayBatDau(), pr.getNgayKetThuc(), pr.getPhamViApDung(), posSelectedMovieId, todayKey, errUnused)) {
                    double rawDisc = totalAfterPoints * (pr.getPhanTramGiam() / 100.0);
                    if (pr.getMucGiamToiDa() > 0.0 && rawDisc > pr.getMucGiamToiDa()) {
                        rawDisc = pr.getMucGiamToiDa();
                    }
                    rawDisc = std::min(rawDisc, posSeatTotal * 0.10);
                    posDiscountAmount = rawDisc;
                    matchedSql = true;
                }
                break;
            }
        }

        if (!matchedSql) {
            sqlite3* dbPtr = nullptr;
            if (sqlite3_open("DATA/cinema.db", &dbPtr) == SQLITE_OK) {
                std::string q = "SELECT phanTramGiam, mucGiamToiDa, maCode, maKhuyenMai, ngayBatDau, ngayKetThuc, phamViApDung FROM promotions;";
                sqlite3_stmt* stmt = nullptr;
                if (sqlite3_prepare_v2(dbPtr, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                    while (sqlite3_step(stmt) == SQLITE_ROW) {
                        double pct = sqlite3_column_double(stmt, 0);
                        double maxDisc = sqlite3_column_double(stmt, 1);
                        const char* cStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                        const char* idStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
                        const char* sStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
                        const char* eStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
                        const char* pStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
                        std::string codeDb = cStr ? cStr : "";
                        std::string idDb = idStr ? idStr : "";
                        std::transform(codeDb.begin(), codeDb.end(), codeDb.begin(), ::toupper);
                        std::transform(idDb.begin(), idDb.end(), idDb.begin(), ::toupper);

                        if (upperCode == codeDb || upperCode == idDb) {
                            if (validatePosPromoEligibility(sStr ? sStr : "", eStr ? eStr : "", pStr ? pStr : "All", posSelectedMovieId, todayKey, errUnused)) {
                                double rawDisc = totalAfterPoints * (pct / 100.0);
                                if (maxDisc > 0.0 && rawDisc > maxDisc) rawDisc = maxDisc;
                                rawDisc = std::min(rawDisc, posSeatTotal * 0.10);
                                posDiscountAmount = rawDisc;
                                matchedSql = true;
                            }
                            break;
                        }
                    }
                    sqlite3_finalize(stmt);
                }
                sqlite3_close(dbPtr);
            }
        }

        if (!matchedSql) {
            posDiscountAmount = 0.0;
            posVoucherApplied = false;
        }
        if (posDiscountAmount > totalAfterPoints) posDiscountAmount = totalAfterPoints;
    }

    posGrandTotal = totalAfterPoints - posDiscountAmount;
    if (posGrandTotal < 0.0) posGrandTotal = 0.0;

    if (posPaymentMethod == 0) {
        if (inputPosCashGiven) {
            std::string rawCash = inputPosCashGiven->getText();
            posCashGivenAmount = rawCash.empty() ? 0.0 : parseDigitsToDouble(rawCash);
        } else {
            posCashGivenAmount = 0.0;
        }
    } else {
        posCashGivenAmount = 0.0;
    }
}

void CinemaUIApp::refreshPosShowtimesDropdown() {
    // 1. Build posAvailableDates from a single canonical local system date (no hard-coded date, no timezone drift)
    posAvailableDates.clear();
    std::time_t nowSec = std::time(nullptr);
    std::tm localToday = {};
#ifdef _WIN32
    localtime_s(&localToday, &nowSec);
#else
    localtime_r(&nowSec, &localToday);
#endif
    int baseYear = localToday.tm_year;
    int baseMon  = localToday.tm_mon;
    int baseMday = localToday.tm_mday;

    for (int dayOff = 0; dayOff < 7; ++dayOff) {
        std::tm dayTm = {};
        dayTm.tm_year  = baseYear;
        dayTm.tm_mon   = baseMon;
        dayTm.tm_mday  = baseMday + dayOff;
        dayTm.tm_hour  = 12;
        dayTm.tm_min   = 0;
        dayTm.tm_sec   = 0;
        dayTm.tm_isdst = -1;
        std::mktime(&dayTm);
        char b[32];
        std::snprintf(b, sizeof(b), "%02d/%02d/%04d", dayTm.tm_mday, dayTm.tm_mon + 1, dayTm.tm_year + 1900);
        posAvailableDates.push_back(std::string(b));
    }
    std::string todayReal = !posAvailableDates.empty() ? posAvailableDates[0] : getRealTimeTodayStr();

    // Also append any additional dates present in showtimeList (sorted chronologically after the 7-day window)
    for (const auto& st : showtimeList) {
        if (!st.getNgayChieu().empty() &&
            std::find(posAvailableDates.begin(), posAvailableDates.end(), st.getNgayChieu()) == posAvailableDates.end()) {
            posAvailableDates.push_back(st.getNgayChieu());
        }
    }

    auto isRoomActive = [this](const std::string& rId) -> bool {
        for (const auto& rm : roomList) {
            if (rm.getMaPhong() == rId) {
                return (rm.getTrangThaiPhong() != "TamNgung");
            }
        }
        return true;
    };

    // Always default to local system today on first open (do not jump to another date)
    if (posSelectedDateStr.empty() || std::find(posAvailableDates.begin(), posAvailableDates.end(), posSelectedDateStr) == posAvailableDates.end()) {
        posSelectedDateStr = todayReal;
    }

    // 2. Filter posAvailableMovieIds: ONLY movies having active showtimes on posSelectedDateStr
    posAvailableMovieIds.clear();
    for (const auto& m : movieList) {
        bool hasOnDate = false;
        for (const auto& st : showtimeList) {
            if (st.getMaPhim() == m.getMaPhim() && st.getNgayChieu() == posSelectedDateStr && isRoomActive(st.getMaPhong())) {
                hasOnDate = true;
                break;
            }
        }
        if (hasOnDate) {
            posAvailableMovieIds.push_back(m.getMaPhim());
        }
    }

    if (posAvailableMovieIds.empty()) {
        posSelectedMovieId = "";
    } else {
        if (posSelectedMovieId.empty() ||
            std::find(posAvailableMovieIds.begin(), posAvailableMovieIds.end(), posSelectedMovieId) == posAvailableMovieIds.end()) {
            posSelectedMovieId = posAvailableMovieIds[0];
        }
    }

    // 3. Build posFilteredShowtimeIds: ONLY showtimes of posSelectedMovieId on posSelectedDateStr
    posFilteredShowtimeIds.clear();
    if (!posSelectedDateStr.empty() && !posSelectedMovieId.empty()) {
        for (const auto& st : showtimeList) {
            if (!isRoomActive(st.getMaPhong())) continue;
            if (st.getNgayChieu() == posSelectedDateStr && st.getMaPhim() == posSelectedMovieId) {
                posFilteredShowtimeIds.push_back(st.getMaSuatChieu());
            }
        }
    }

    if (posFilteredShowtimeIds.empty()) {
        currentShowtimeId = "";
    } else {
        bool foundCurrent = false;
        for (const auto& id : posFilteredShowtimeIds) {
            if (id == currentShowtimeId) {
                foundCurrent = true;
                break;
            }
        }
        if (!foundCurrent) {
            currentShowtimeId = posFilteredShowtimeIds[0];
        }
    }
}

void CinemaUIApp::setupSeatBookingView() {
    float leftColX = sidebarWidth + 14.f;            // 264.f
    float leftColW = 948.f;                          // 264..1212
    float rightStartX = leftColX + leftColW + 14.f;  // 1226.f
    float rightW = 450.f;                            // 1226..1676 (safe right margin)

    posShowSeatMap = true;
    posDateScrollOffset = 0;
    posMovieScrollOffset = 0;
    posShowtimeScrollOffset = 0;
    posPaymentMethod = -1; // -1: Chưa chọn phương thức thanh toán
    posCashGivenAmount = 0.0;
    posCustomCashEdited = false;

    // Always start with clean empty F&B cart, points redemption, and closed modals when opening POS
    posSelectedFnb.clear();
    posFnbScrollPage = 0;
    posSeatScrollOffset = 0.f;
    posFnbScrollOffset = 0.f;
    posFnbModalOpen = false;
    posFnbModalCategory = 0;
    posFnbModalScrollOffset = 0;
    posPointsModalOpen = false;
    posRedeemedPoints = 0;
    posPointsDiscount = 0.0;

    posSelectedDateStr = "";
    posSelectedMovieId = "";
    currentShowtimeId = "";
    posPromoDropdownOpen = false;
    posPromoScrollOffset = 0;

    refreshPosShowtimesDropdown();

    // Header POS: remove "Làm mới lịch chiếu" and "Đổi ca / Thoát" buttons from top-right
    btnPosRefresh.reset();
    btnPosLogout.reset();

    btnPosLock = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Secondary);
    btnPosDateToday = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Primary);
    btnPosDateTomorrow = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Secondary);
    btnPosMovie1 = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Secondary);
    btnPosMovie2 = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Primary);
    btnPosShowtime = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Primary);
    btnPosSeatRefresh = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Secondary);

    // "Xóa tất cả" button in Card 1 (GHẾ ĐANG CHỌN)
    btnPosSeatClear = std::make_unique<RoundRectButton>(
        "Xóa tất cả",
        sf::Vector2f(rightStartX + rightW - 96.f, 81.f),
        sf::Vector2f(82.f, 26.f),
        ButtonStyle::Secondary,
        4.f
    );
    btnPosSeatClear->setFontSize(Theme::scaleFont(16));
    btnPosSeatClear->setCustomColors(
        sf::Color(255, 255, 255),
        sf::Color(254, 242, 242),
        sf::Color(254, 226, 226),
        sf::Color(255, 255, 255)
    );
    btnPosSeatClear->setTextColor(sf::Color(239, 68, 68));
    btnPosSeatClear->setOnClick([this]() {
        for (auto& s : currentSeats) {
            s.isSelected = false;
        }
        selectedSeatCodes.clear();
        recalculatePosTotals();
    });

    // 2. Card 2: F&B Controls ("+ Chọn món F&B" opens dedicated F&B Picker Modal)
    if (fnbList.empty()) {
        db.docDanhSachFAndB(fnbList);
    }
    if (fnbImageTextures.empty()) {
        reloadFnbImageTextures();
    }
    posFnbDropdown.reset();

    btnPosAddFnb = std::make_unique<RoundRectButton>(
        "+ Chọn món F&B",
        sf::Vector2f(rightStartX + rightW - 160.f, 254.f),
        sf::Vector2f(146.f, 28.f),
        ButtonStyle::Primary,
        6.f
    );
    btnPosAddFnb->setFontSize(Theme::scaleFont(16));
    btnPosAddFnb->setCustomColors(
        sf::Color(245, 158, 11),
        sf::Color(217, 119, 6),
        sf::Color(180, 83, 9),
        sf::Color(203, 213, 225)
    );
    btnPosAddFnb->setOnClick([this]() {
        if (currentUserRole == "Staff") {
            std::string openCa;
            if (!ensureStaffHasOpenShiftForPos(openCa, true)) return;
        }
        if (fnbList.empty()) db.docDanhSachFAndB(fnbList);
        if (fnbImageTextures.empty()) reloadFnbImageTextures();
        posFnbModalOpen = true;
        posFnbModalCategory = 0;
        posFnbModalScrollOffset = 0;
        posPromoDropdownOpen = false;
        posPointsModalOpen = false;
        if (inputPosFnbSearch) {
            inputPosFnbSearch->setText("");
            inputPosFnbSearch->setFocused(false); // Do not auto-focus search box on modal open
        }
    });

    // Search input inside F&B Picker Modal (modal at x = 524, y = 206, w = 680, h = 560)
    inputPosFnbSearch = std::make_unique<UIInputBox>(
        sf::Vector2f(548.f, 266.f),
        sf::Vector2f(632.f, 36.f),
        "Tìm tên món bắp, nước, combo...",
        Theme::scaleFont(14)
    );
    inputPosFnbSearch->setTextInset(34.f);
    inputPosFnbSearch->setCornerRadius(8.f);
    inputPosFnbSearch->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));

    btnPosAddQuickCombo = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Secondary);
    btnPosClearFnb = std::make_unique<RoundRectButton>("", sf::Vector2f(-1000.f, -1000.f), sf::Vector2f(1.f, 1.f), ButtonStyle::Secondary);

    // 3. Card 3: Customer Loyalty & Promotion Voucher
    inputPosMemberPhone = std::make_unique<UIInputBox>(
        sf::Vector2f(rightStartX + 14.f, 438.f),
        sf::Vector2f(rightW - 28.f - 90.f, 32.f),
        "Nhập SĐT hoặc Mã thẻ...",
        13
    );
    inputPosMemberPhone->setText("");
    posMemberId = "";
    posMemberName = "";
    posMemberTier = "";
    posMemberPoints = 0;

    btnPosApplyMember = std::make_unique<RoundRectButton>(
        "Tra cứu",
        sf::Vector2f(rightStartX + rightW - 14.f - 84.f, 438.f),
        sf::Vector2f(84.f, 32.f),
        ButtonStyle::Secondary,
        6.f
    );
    btnPosApplyMember->setFontSize(Theme::scaleFont(16));
    btnPosApplyMember->setCustomColors(
        sf::Color(240, 249, 255),
        sf::Color(224, 242, 254),
        sf::Color(186, 230, 253),
        sf::Color(241, 245, 249)
    );
    btnPosApplyMember->setTextColor(sf::Color(2, 132, 199));
    btnPosApplyMember->setOnClick([this]() {
        std::string query = inputPosMemberPhone ? inputPosMemberPhone->getText() : "";
        if (query.empty()) {
            posMemberId = "";
            posMemberName = "";
            posMemberTier = "";
            posMemberPoints = 0;
            posRedeemedPoints = 0;
            posPointsDiscount = 0.0;
            recalculatePosTotals();
            if (confirmPopup) confirmPopup->show("TRA CỨU THÀNH VIÊN", "Vui lòng nhập Số điện thoại hoặc Mã khách hàng để tra cứu!", ButtonStyle::Primary, "Đóng", "");
            return;
        }

        sqlite3* dbPtr = nullptr;
        bool found = false;
        if (sqlite3_open("DATA/cinema.db", &dbPtr) == SQLITE_OK) {
            std::string sql = "SELECT u.maNguoiDung, u.hoTen, c.hangThanhVien, c.diemTichLuy "
                              "FROM users u INNER JOIN customers c ON u.maNguoiDung = c.maKhachHang "
                              "WHERE (u.vaiTro = 'Customer' OR u.vaiTro IS NULL) AND "
                              "(u.soDienThoai = '" + query + "' OR u.soDienThoai LIKE '" + query + "%' OR u.maNguoiDung = '" + query + "' OR c.maKhachHang = '" + query + "') LIMIT 1;";
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(dbPtr, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                if (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char* uid = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                    const char* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                    const char* tier = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                    int pts = sqlite3_column_int(stmt, 3);
                    posMemberId = uid ? uid : "";
                    posMemberName = name ? name : "Khách thành viên";
                    posMemberTier = tier ? tier : "Thường";
                    posMemberPoints = pts;
                    posRedeemedPoints = 0;
                    posPointsDiscount = 0.0;
                    found = true;
                }
                sqlite3_finalize(stmt);
            }
            sqlite3_close(dbPtr);
        }

        if (!found) {
            posMemberId = "";
            posMemberName = "";
            posMemberTier = "";
            posMemberPoints = 0;
            posRedeemedPoints = 0;
            posPointsDiscount = 0.0;
            if (confirmPopup) {
                confirmPopup->show(
                    "KHÔNG TÌM THẤY",
                    "Không tìm thấy khách hàng thành viên với SĐT / Mã thẻ: " + query,
                    ButtonStyle::Primary,
                    "+ Thêm khách hàng mới",
                    "Đóng"
                );
                confirmPopup->setOnConfirm([this, query]() {
                    openPosQuickRegModal(query);
                });
            }
        }
        recalculatePosTotals();
    });

    // Quick Register Member Modal Inputs (POS)
    posQuickRegModalOpen = false;
    posQuickRegError.clear();
    inputPosQuickRegPhone = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f), sf::Vector2f(492.f, 40.f), "Nhập số điện thoại (VD: 0912345678)", Theme::scaleFont(15)
    );
    inputPosQuickRegPhone->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputPosQuickRegPhone->setCornerRadius(8.f);

    inputPosQuickRegName = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f), sf::Vector2f(492.f, 40.f), "Nhập họ và tên khách hàng", Theme::scaleFont(15)
    );
    inputPosQuickRegName->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputPosQuickRegName->setCornerRadius(8.f);

    inputPosQuickRegEmail = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f), sf::Vector2f(492.f, 40.f), "Nhập email (không bắt buộc)", Theme::scaleFont(15)
    );
    inputPosQuickRegEmail->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputPosQuickRegEmail->setCornerRadius(8.f);

    // Points Redemption Button (next to member bar) & Modal Input
    btnPosOpenPointsModal = std::make_unique<RoundRectButton>(
        "Quy đổi điểm",
        sf::Vector2f(rightStartX + rightW - 14.f - 108.f, 476.f),
        sf::Vector2f(108.f, 28.f),
        ButtonStyle::Secondary,
        6.f
    );
    btnPosOpenPointsModal->setFontSize(Theme::scaleFont(14));
    btnPosOpenPointsModal->setOnClick([this]() {
        if (posMemberId.empty() || posMemberPoints <= 0) return;
        posPointsModalOpen = true;
        posPromoDropdownOpen = false;
        posFnbModalOpen = false;
        if (inputPosRedeemPoints) {
            inputPosRedeemPoints->setText(posRedeemedPoints > 0 ? std::to_string(posRedeemedPoints) : "");
            inputPosRedeemPoints->setFocused(true);
        }
    });

    inputPosRedeemPoints = std::make_unique<UIInputBox>(
        sf::Vector2f(628.f, 456.f),
        sf::Vector2f(310.f, 38.f),
        "Nhập số điểm muốn quy đổi...",
        Theme::scaleFont(14)
    );
    inputPosRedeemPoints->setCornerRadius(8.f);
    inputPosRedeemPoints->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));

    // Voucher Input + Separate "Chọn mã" Picker Button + "Áp dụng" Button
    inputPosVoucher = std::make_unique<UIInputBox>(
        sf::Vector2f(rightStartX + 14.f, 530.f),
        sf::Vector2f(rightW - 28.f - 174.f, 32.f),
        "Nhập mã voucher...",
        13
    );
    inputPosVoucher->setText("");
    posVoucherCode = "";
    posVoucherApplied = false;

    btnPosOpenVoucherPicker = std::make_unique<RoundRectButton>(
        "Chọn mã",
        sf::Vector2f(rightStartX + rightW - 14.f - 168.f, 530.f),
        sf::Vector2f(80.f, 32.f),
        ButtonStyle::Secondary,
        6.f
    );
    btnPosOpenVoucherPicker->setFontSize(Theme::scaleFont(14));
    btnPosOpenVoucherPicker->setCustomColors(
        sf::Color(240, 249, 255),
        sf::Color(224, 242, 254),
        sf::Color(186, 230, 253),
        sf::Color(241, 245, 249)
    );
    btnPosOpenVoucherPicker->setTextColor(sf::Color(2, 132, 199));
    btnPosOpenVoucherPicker->setOnClick([this]() {
        posPromoDropdownOpen = true;
        posPromoScrollOffset = 0;
        posFnbModalOpen = false;
        posPointsModalOpen = false;
    });

    btnPosApplyVoucher = std::make_unique<RoundRectButton>(
        "Áp dụng",
        sf::Vector2f(rightStartX + rightW - 14.f - 82.f, 530.f),
        sf::Vector2f(82.f, 32.f),
        ButtonStyle::Primary,
        6.f
    );
    btnPosApplyVoucher->setFontSize(Theme::scaleFont(15));
    btnPosApplyVoucher->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(148, 163, 184)
    );
    btnPosApplyVoucher->setOnClick([this]() {
        std::string vCode = inputPosVoucher ? inputPosVoucher->getText() : "";
        size_t f = vCode.find_first_not_of(" \t\r\n");
        if (f == std::string::npos) vCode.clear();
        else vCode = vCode.substr(f, vCode.find_last_not_of(" \t\r\n") - f + 1);

        if (vCode.empty()) {
            posVoucherApplied = false;
            posVoucherCode = "";
            if (btnPosApplyVoucher) {
                btnPosApplyVoucher->setText("Áp dụng");
                btnPosApplyVoucher->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
            }
            recalculatePosTotals();
            return;
        }

        std::string upperV = vCode;
        std::transform(upperV.begin(), upperV.end(), upperV.begin(), ::toupper);

        bool foundInDb = false;
        std::string foundCode = upperV;
        std::string dStart, dEnd, dScope = "All";

        sqlite3* dbPtr = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbPtr) == SQLITE_OK) {
            std::string q = "SELECT maCode, maKhuyenMai, ngayBatDau, ngayKetThuc, phamViApDung FROM promotions;";
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(dbPtr, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char* c1 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                    const char* c2 = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                    const char* cS = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                    const char* cE = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
                    const char* cP = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
                    std::string s1 = c1 ? c1 : "";
                    std::string s2 = c2 ? c2 : "";
                    std::string u1 = s1, u2 = s2;
                    std::transform(u1.begin(), u1.end(), u1.begin(), ::toupper);
                    std::transform(u2.begin(), u2.end(), u2.begin(), ::toupper);
                    if (upperV == u1 || upperV == u2) {
                        foundInDb = true;
                        if (!s1.empty()) foundCode = s1;
                        dStart = cS ? cS : "";
                        dEnd = cE ? cE : "";
                        dScope = cP ? cP : "All";
                        break;
                    }
                }
                sqlite3_finalize(stmt);
            }
            sqlite3_close(dbPtr);
        }

        if (!foundInDb) {
            posVoucherApplied = false;
            posVoucherCode = "";
            if (btnPosApplyVoucher) {
                btnPosApplyVoucher->setText("Áp dụng");
                btnPosApplyVoucher->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
            }
            recalculatePosTotals();
            if (confirmPopup) {
                confirmPopup->show("MÃ KHÔNG HỢP LỆ", "Mã khuyến mãi '" + vCode + "' không tồn tại trong hệ thống!\nVui lòng kiểm tra lại hoặc bấm 'Chọn mã' để xem danh sách khả dụng.", ButtonStyle::Danger, "Đóng", "");
            }
            return;
        }

        int todayKey = DateFormat::dateKey(getRealTimeTodayStr());
        std::string errMsg;
        if (!validatePosPromoEligibility(dStart, dEnd, dScope, posSelectedMovieId, todayKey, errMsg)) {
            posVoucherApplied = false;
            posVoucherCode = "";
            if (btnPosApplyVoucher) {
                btnPosApplyVoucher->setText("Áp dụng");
                btnPosApplyVoucher->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
            }
            recalculatePosTotals();
            if (confirmPopup) {
                confirmPopup->show("KHÔNG THỂ ÁP DỤNG MÃ", errMsg, ButtonStyle::Danger, "Đóng", "");
            }
            return;
        }

        posVoucherCode = foundCode;
        posVoucherApplied = true;
        if (inputPosVoucher) inputPosVoucher->setText(foundCode);
        if (btnPosApplyVoucher) {
            btnPosApplyVoucher->setText("Đã dùng");
            btnPosApplyVoucher->setCustomColors(sf::Color(5, 150, 105), sf::Color(4, 120, 87), sf::Color(6, 95, 70), sf::Color(148, 163, 184));
        }
        posPromoDropdownOpen = false;
        recalculatePosTotals();
    });

    // 4. Card 4: Payment & Cash Input & Checkout Buttons
    float halfCashW = (rightW - 28.f - 12.f) * 0.5f; // 205.f
    inputPosCashGiven = std::make_unique<UIInputBox>(
        sf::Vector2f(rightStartX + 14.f, 704.f),
        sf::Vector2f(halfCashW, 34.f),
        "Nhập tiền khách đưa...",
        14
    );
    inputPosCashGiven->setText("");

    btnPosCheckout = std::make_unique<RoundRectButton>(
        "THANH TOÁN & IN VÉ",
        sf::Vector2f(rightStartX + 14.f, 858.f),
        sf::Vector2f(292.f, 44.f),
        ButtonStyle::Primary,
        8.f
    );
    btnPosCheckout->setFontSize(Theme::scaleFont(16));
    btnPosCheckout->setCustomColors(
        sf::Color(5, 150, 105),
        sf::Color(4, 120, 87),
        sf::Color(6, 95, 70),
        sf::Color(148, 163, 184)
    );
    btnPosCheckout->setOnClick([this]() {
        if (currentUserRole == "Staff") {
            std::string openCa;
            if (!ensureStaffHasOpenShiftForPos(openCa, true)) return;
        }

        if (selectedSeatCodes.empty() && posSelectedFnb.empty()) {
            if (confirmPopup) {
                confirmPopup->show("CHƯA CHỌN VÉ / DỊCH VỤ", "Vui lòng chọn ít nhất 1 ghế trên sơ đồ hoặc món F&B trước khi thanh toán!", ButtonStyle::Primary, "Đóng", "");
            }
            return;
        }

        if (posPaymentMethod < 0 || posPaymentMethod > 2) {
            if (confirmPopup) {
                confirmPopup->show("CHƯA CHỌN PHƯƠNG THỨC", "Vui lòng chọn phương thức thanh toán (Tiền mặt, Quét QR hoặc Thẻ POS) trước khi thanh toán!", ButtonStyle::Danger, "Đóng", "");
            }
            return;
        }

        if (posPaymentMethod == 0) { // CASH
            if (posCashGivenAmount < posGrandTotal) {
                if (confirmPopup) {
                    confirmPopup->show(
                        "TIỀN KHÁCH ĐƯA KHÔNG ĐỦ",
                        "Số tiền khách đưa (" + formatVND(posCashGivenAmount) + ") không đủ để thanh toán đơn hàng (" + formatVND(posGrandTotal) + ")!\nVui lòng nhập đúng số tiền khách đưa trước khi thanh toán.",
                        ButtonStyle::Danger,
                        "Đóng",
                        ""
                    );
                }
                return;
            }
        }

        std::string payMethodStr = (posPaymentMethod == 0) ? "CASH" : ((posPaymentMethod == 1) ? "QR_PAY" : "CARD");
        std::string payMethodVN = (posPaymentMethod == 0) ? "Tiền mặt" : ((posPaymentMethod == 1) ? "Quét QR" : "Thẻ POS");

        std::string seatListStr = "";
        for (size_t i = 0; i < selectedSeatCodes.size(); ++i) {
            seatListStr += selectedSeatCodes[i];
            if (i + 1 < selectedSeatCodes.size()) seatListStr += ", ";
        }

        if (confirmPopup) {
            std::string popupTitle = "XÁC NHẬN THANH TOÁN TIỀN MẶT & IN VÉ";
            std::string popupBody = "Suất chiếu: " + currentShowtimeId +
                "\nGhế đã chọn (" + std::to_string(selectedSeatCodes.size()) + " vé): " + (seatListStr.empty() ? "Không" : seatListStr) +
                "\nPhương thức: Tiền mặt" +
                "\nTổng đơn hàng: " + formatVND(posGrandTotal) +
                "\nTiền khách đưa: " + formatVND(posCashGivenAmount) +
                "\nTiền thối lại: " + formatVND(std::max(0.0, posCashGivenAmount - posGrandTotal));
            std::string confirmBtnText = "Xác nhận & In vé";

            if (posPaymentMethod == 1) {
                popupTitle = "XÁC NHẬN THANH TOÁN QUÉT MÃ QR";
                popupBody = "Yêu cầu khách quét mã QR để chuyển khoản:\n"
                            "• Số tiền thanh toán: " + formatVND(posGrandTotal) + "\n"
                            "• Cổng thanh toán: VietQR / MoMo POS\n"
                            "• Suất chiếu: " + currentShowtimeId + " (" + std::to_string(selectedSeatCodes.size()) + " vé)\n\n"
                            "Chỉ nhấn 'Xác nhận Đã Nhận Tiền' sau khi hệ thống cổng thanh toán báo Giao dịch thành công.";
                confirmBtnText = "Xác nhận Đã Nhận Tiền";
            } else if (posPaymentMethod == 2) {
                popupTitle = "XÁC NHẬN THANH TOÁN THẺ POS";
                popupBody = "Quẹt hoặc cắm thẻ qua thiết bị POS thanh toán:\n"
                            "• Số tiền thanh toán: " + formatVND(posGrandTotal) + "\n"
                            "• Thiết bị: Máy POS quầy " + (currentPosTerminal.empty() ? "01" : currentPosTerminal) + "\n"
                            "• Suất chiếu: " + currentShowtimeId + " (" + std::to_string(selectedSeatCodes.size()) + " vé)\n\n"
                            "Chỉ nhấn 'Xác nhận Đã Nhận Tiền' sau khi máy POS in hóa đơn cà thẻ thành công.";
                confirmBtnText = "Xác nhận Đã Nhận Tiền";
            }

            confirmPopup->show(
                popupTitle,
                popupBody,
                ButtonStyle::Primary,
                confirmBtnText,
                "Quay lại"
            );
            confirmPopup->setOnConfirm([this, payMethodStr]() {
                static bool s_posCheckoutBusy = false;
                if (s_posCheckoutBusy) return;
                s_posCheckoutBusy = true;
                struct BusyReset {
                    bool& flag;
                    ~BusyReset() { flag = false; }
                } busyGuard{s_posCheckoutBusy};

                if (selectedSeatCodes.empty() && posSelectedFnb.empty()) return;

                auto generateNextSeqId = [](sqlite3* conn, const char* prefix, const std::vector<const char*>& queries) -> std::string {
                    int maxNum = 0;
                    std::size_t pLen = std::strlen(prefix);
                    std::set<std::string> existing;
                    for (const char* q : queries) {
                        sqlite3_stmt* st = nullptr;
                        if (sqlite3_prepare_v2(conn, q, -1, &st, nullptr) == SQLITE_OK) {
                            while (sqlite3_step(st) == SQLITE_ROW) {
                                const char* raw = reinterpret_cast<const char*>(sqlite3_column_text(st, 0));
                                if (!raw) continue;
                                std::string s(raw);
                                existing.insert(s);
                                if (s.size() > pLen && s.compare(0, pLen, prefix) == 0) {
                                    std::string numPart = s.substr(pLen);
                                    bool allDig = !numPart.empty() && std::all_of(numPart.begin(), numPart.end(),
                                        [](unsigned char ch) { return std::isdigit(ch) != 0; });
                                    if (allDig) {
                                        try {
                                            int v = std::stoi(numPart);
                                            if (v > maxNum) maxNum = v;
                                        } catch (...) {}
                                    }
                                }
                            }
                            sqlite3_finalize(st);
                        }
                    }
                    int cand = maxNum + 1;
                    while (true) {
                        char buf[32];
                        std::snprintf(buf, sizeof(buf), "%s%02d", prefix, cand++);
                        std::string id(buf);
                        if (existing.find(id) == existing.end()) return id;
                    }
                };

                sqlite3* dbConn = nullptr;
                std::string invId;
                std::string payTxnId;
                std::string txError;
                bool txCommitted = false;
                int earnedPtsCommitted = 0;
                int redeemedPtsCommitted = 0;

                if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
                    if (sqlite3_exec(dbConn, "BEGIN IMMEDIATE TRANSACTION;", nullptr, nullptr, nullptr) != SQLITE_OK) {
                        txError = std::string("Không thể bắt đầu giao dịch CSDL: ") + sqlite3_errmsg(dbConn);
                        sqlite3_close(dbConn);
                    } else {
                        bool txOk = true;

                        // Re-verify Double Booking in SQLite directly inside the active transaction
                        bool conflict = false;
                        std::vector<std::string> conflictSeats;
                        if (!selectedSeatCodes.empty()) {
                            for (const auto& code : selectedSeatCodes) {
                                sqlite3_stmt* chkStmt = nullptr;
                                if (sqlite3_prepare_v2(dbConn, "SELECT trangThai FROM seat_status WHERE maSuatChieu = ? AND maGhe = ?;", -1, &chkStmt, nullptr) == SQLITE_OK) {
                                    sqlite3_bind_text(chkStmt, 1, currentShowtimeId.c_str(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_text(chkStmt, 2, code.c_str(), -1, SQLITE_TRANSIENT);
                                    if (sqlite3_step(chkStmt) == SQLITE_ROW) {
                                        const char* st = reinterpret_cast<const char*>(sqlite3_column_text(chkStmt, 0));
                                        if (st && std::string(st) == "DaDat") {
                                            conflict = true;
                                            conflictSeats.push_back(code);
                                        }
                                    }
                                    sqlite3_finalize(chkStmt);
                                }
                            }
                            if (conflict) {
                                sqlite3_exec(dbConn, "ROLLBACK;", nullptr, nullptr, nullptr);
                                sqlite3_close(dbConn);
                                refreshSeatsForShowtime(currentShowtimeId);
                                std::string errSeats = "";
                                for (size_t i = 0; i < conflictSeats.size(); ++i) {
                                    errSeats += conflictSeats[i] + (i + 1 < conflictSeats.size() ? ", " : "");
                                }
                                if (confirmPopup) {
                                    confirmPopup->show(
                                        "GHẾ ĐÃ ĐƯỢC ĐẶT TRƯỚC",
                                        "Ghế [" + errSeats + "] vừa được quầy khác hoặc khách online thanh toán thành công!\nVui lòng chọn ghế khác.",
                                        ButtonStyle::Danger,
                                        "Đóng",
                                        ""
                                    );
                                }
                                return;
                            }
                        }

                        // Always verify live OPEN (DangLam, unlocked) shift for logged-in staff directly from SQLite inside the transaction
                        std::string verifiedShiftId;
                        {
                            sqlite3_stmt* shStmt = nullptr;
                            const char* qActiveShift =
                                "SELECT maCa FROM shift_managements "
                                "WHERE maNhanVien = ? AND trangThai = 'DangLam' "
                                "  AND COALESCE(daKhoaBaoCao, 'false') NOT IN ('true', '1') "
                                "ORDER BY maCa DESC LIMIT 1;";
                            if (sqlite3_prepare_v2(dbConn, qActiveShift, -1, &shStmt, nullptr) == SQLITE_OK) {
                                sqlite3_bind_text(shStmt, 1, currentUserId.c_str(), -1, SQLITE_TRANSIENT);
                                if (sqlite3_step(shStmt) == SQLITE_ROW) {
                                    const char* cCa = reinterpret_cast<const char*>(sqlite3_column_text(shStmt, 0));
                                    if (cCa && cCa[0] != '\0') verifiedShiftId = cCa;
                                }
                                sqlite3_finalize(shStmt);
                            }
                        }

                        if (currentUserRole == "Staff" && verifiedShiftId.empty()) {
                            sqlite3_exec(dbConn, "ROLLBACK;", nullptr, nullptr, nullptr);
                            sqlite3_close(dbConn);
                            currentShiftId.clear();
                            shiftIsClosed = true;
                            selectedSeatCodes.clear();
                            posSelectedFnb.clear();
                            posSeatScrollOffset = 0.f;
                            posFnbScrollOffset = 0.f;
                            refreshSeatsForShowtime(currentShowtimeId);
                            recalculatePosTotals();
                            if (confirmPopup) {
                                confirmPopup->show(
                                    "CA LÀM VIỆC ĐÃ ĐÓNG",
                                    "Ca làm việc của bạn đã bị chốt/khóa hoặc chưa được mở.\nGiao dịch chưa được ghi nhận và các ghế tạm chọn đã được giải phóng.\nVui lòng vào mục 'Chốt ca & Báo cáo' để mở ca mới trước khi bán vé.",
                                    ButtonStyle::Danger,
                                    "Đóng",
                                    ""
                                );
                            }
                            return;
                        }
                        currentShiftId = verifiedShiftId;

                        // Generate unique sequential HD%02d invoice ID and GD%02d payment transaction ID
                        invId = generateNextSeqId(dbConn, "HD", {
                            "SELECT maHoaDon FROM invoices WHERE maHoaDon LIKE 'HD%';",
                            "SELECT maHoaDon FROM shift_invoice_links WHERE maHoaDon LIKE 'HD%';",
                            "SELECT maHoaDon FROM tickets WHERE maHoaDon LIKE 'HD%';",
                            "SELECT maHoaDon FROM invoice_fb_items WHERE maHoaDon LIKE 'HD%';"
                        });
                        payTxnId = generateNextSeqId(dbConn, "GD", {
                            "SELECT maGiaoDich FROM invoices WHERE maGiaoDich LIKE 'GD%';"
                        });

                        std::time_t tNow = std::time(nullptr);
                        char tBuf[32];
                        std::strftime(tBuf, sizeof(tBuf), "%d/%m/%Y %H:%M:%S", std::localtime(&tNow));

                        // Compute canonical financial snapshot once inside the transaction:
                        // tienGoc = tickets + F&B subtotal (before voucher & points)
                        // tienGiamVoucher = actual voucher discount applied (capped at tienGoc)
                        // soDiemQuyDoi / tienGiamDiem = actual redeemed points & discount (1 point = 100 VND)
                        // tongTien = max(0, tienGoc - tienGiamVoucher - tienGiamDiem)
                        long long rawOriginTotal = std::max(0LL, static_cast<long long>(std::round(posSeatTotal + posFnbTotal)));

                        std::string appliedPromoId;
                        std::string appliedPromoName;
                        long long appliedPromoDiscount = 0;
                        if (posVoucherApplied && !posVoucherCode.empty() && posDiscountAmount > 0.0) {
                            for (const auto& pr : promoList) {
                                if (pr.getMaCode() == posVoucherCode || pr.getMaKhuyenMai() == posVoucherCode) {
                                    appliedPromoId = pr.getMaKhuyenMai();
                                    appliedPromoName = pr.getTenKhuyenMai();
                                    appliedPromoDiscount = std::min(rawOriginTotal, std::max(0LL, static_cast<long long>(std::round(posDiscountAmount))));
                                    break;
                                }
                            }
                        }

                        int dbCurPts = posMemberPoints;
                        int redeemedPtsActual = 0;
                        long long pointDiscInt = 0;
                        if (!posMemberId.empty()) {
                            sqlite3_stmt* curPtStmt = nullptr;
                            if (sqlite3_prepare_v2(dbConn, "SELECT COALESCE(diemTichLuy, 0) FROM customers WHERE maKhachHang = ?;", -1, &curPtStmt, nullptr) == SQLITE_OK) {
                                sqlite3_bind_text(curPtStmt, 1, posMemberId.c_str(), -1, SQLITE_TRANSIENT);
                                if (sqlite3_step(curPtStmt) == SQLITE_ROW) {
                                    dbCurPts = sqlite3_column_int(curPtStmt, 0);
                                }
                                sqlite3_finalize(curPtStmt);
                            }
                            redeemedPtsActual = std::max(0, std::min(posRedeemedPoints, dbCurPts));
                            long long afterVoucher = std::max(0LL, rawOriginTotal - appliedPromoDiscount);
                            pointDiscInt = std::min(afterVoucher, static_cast<long long>(redeemedPtsActual) * 100LL);
                            if (pointDiscInt == 0) redeemedPtsActual = 0;
                        }

                        long long grandTotalInt = std::max(0LL, rawOriginTotal - appliedPromoDiscount - pointDiscInt);

                        // 1. Insert Invoice with complete financial snapshot (parameterized, NULL for optional FKs when empty)
                        {
                            sqlite3_stmt* invStmt = nullptr;
                            const char* qInv =
                                "INSERT INTO invoices (maHoaDon, maKhachHang, maNhanVien, thoiGianLap, tongTien, hinhThucThanhToan, maGiaoDich, trangThaiThanhToan, maCa, maKhuyenMai, tienGiamVoucher, tenVoucher, tienGoc, soDiemQuyDoi, tienGiamDiem) "
                                "VALUES (?, ?, ?, ?, ?, ?, ?, 'DaThanhToan', ?, ?, ?, ?, ?, ?, ?);";
                            if (sqlite3_prepare_v2(dbConn, qInv, -1, &invStmt, nullptr) == SQLITE_OK) {
                                sqlite3_bind_text(invStmt, 1, invId.c_str(), -1, SQLITE_TRANSIENT);
                                if (posMemberId.empty()) sqlite3_bind_null(invStmt, 2);
                                else sqlite3_bind_text(invStmt, 2, posMemberId.c_str(), -1, SQLITE_TRANSIENT);
                                if (currentUserId.empty()) sqlite3_bind_null(invStmt, 3);
                                else sqlite3_bind_text(invStmt, 3, currentUserId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(invStmt, 4, tBuf, -1, SQLITE_TRANSIENT);
                                sqlite3_bind_double(invStmt, 5, static_cast<double>(grandTotalInt));
                                sqlite3_bind_text(invStmt, 6, payMethodStr.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(invStmt, 7, payTxnId.c_str(), -1, SQLITE_TRANSIENT);
                                if (currentShiftId.empty()) sqlite3_bind_null(invStmt, 8);
                                else sqlite3_bind_text(invStmt, 8, currentShiftId.c_str(), -1, SQLITE_TRANSIENT);
                                if (!appliedPromoId.empty() && appliedPromoDiscount > 0) {
                                    sqlite3_bind_text(invStmt, 9, appliedPromoId.c_str(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_double(invStmt, 10, static_cast<double>(appliedPromoDiscount));
                                    sqlite3_bind_text(invStmt, 11, appliedPromoName.c_str(), -1, SQLITE_TRANSIENT);
                                } else {
                                    sqlite3_bind_null(invStmt, 9);
                                    sqlite3_bind_double(invStmt, 10, 0.0);
                                    sqlite3_bind_text(invStmt, 11, "", -1, SQLITE_TRANSIENT);
                                }
                                sqlite3_bind_double(invStmt, 12, static_cast<double>(rawOriginTotal));
                                sqlite3_bind_int(invStmt, 13, redeemedPtsActual);
                                sqlite3_bind_double(invStmt, 14, static_cast<double>(pointDiscInt));
                                if (sqlite3_step(invStmt) != SQLITE_DONE) {
                                    txOk = false;
                                    txError = std::string("Lỗi lưu hóa đơn: ") + sqlite3_errmsg(dbConn);
                                }
                                sqlite3_finalize(invStmt);
                            } else {
                                txOk = false;
                                txError = std::string("Lỗi chuẩn bị lưu hóa đơn: ") + sqlite3_errmsg(dbConn);
                            }
                        }

                        // 1b. Record explicit invoice-to-shift link in shift_invoice_links (same transaction)
                        if (txOk && !currentShiftId.empty()) {
                            sqlite3_stmt* linkStmt = nullptr;
                            const char* qLink = "INSERT INTO shift_invoice_links (maCa, maHoaDon) VALUES (?, ?);";
                            if (sqlite3_prepare_v2(dbConn, qLink, -1, &linkStmt, nullptr) == SQLITE_OK) {
                                sqlite3_bind_text(linkStmt, 1, currentShiftId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(linkStmt, 2, invId.c_str(), -1, SQLITE_TRANSIENT);
                                if (sqlite3_step(linkStmt) != SQLITE_DONE) {
                                    txOk = false;
                                    txError = std::string("Lỗi lưu liên kết hóa đơn với ca: ") + sqlite3_errmsg(dbConn);
                                }
                                sqlite3_finalize(linkStmt);
                            } else {
                                txOk = false;
                                txError = std::string("Lỗi chuẩn bị lưu liên kết hóa đơn với ca: ") + sqlite3_errmsg(dbConn);
                            }
                        }

                        // 1c. Record voucher usage history in invoice_voucher_usage (same transaction, once per invoice)
                        if (txOk && !appliedPromoId.empty() && appliedPromoDiscount > 0) {
                            sqlite3_stmt* vuStmt = nullptr;
                            const char* qVu =
                                "INSERT INTO invoice_voucher_usage (maHoaDon, maKhuyenMai, soTienGiam, thoiDiemApDung) "
                                "VALUES (?, ?, ?, ?);";
                            if (sqlite3_prepare_v2(dbConn, qVu, -1, &vuStmt, nullptr) == SQLITE_OK) {
                                sqlite3_bind_text(vuStmt, 1, invId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(vuStmt, 2, appliedPromoId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_double(vuStmt, 3, static_cast<double>(appliedPromoDiscount));
                                sqlite3_bind_text(vuStmt, 4, tBuf, -1, SQLITE_TRANSIENT);
                                if (sqlite3_step(vuStmt) != SQLITE_DONE) {
                                    txOk = false;
                                    txError = std::string("Lỗi lưu lịch sử áp dụng voucher: ") + sqlite3_errmsg(dbConn);
                                }
                                sqlite3_finalize(vuStmt);
                            } else {
                                txOk = false;
                                txError = std::string("Lỗi chuẩn bị lưu lịch sử voucher: ") + sqlite3_errmsg(dbConn);
                            }
                        }

                        // 2. Insert Tickets & Seat Status (store gross original ticket price; discounts are recorded on invoices & usage tables)
                        for (size_t i = 0; txOk && i < selectedSeatCodes.size(); ++i) {
                            const auto& code = selectedSeatCodes[i];
                            double originalTicketPrice = 75000.0;
                            const auto seatPrice = currentSeatPricesById.find(code);
                            if (seatPrice != currentSeatPricesById.end()) originalTicketPrice = seatPrice->second;
                            long long ticketPrice = static_cast<long long>(std::round(originalTicketPrice));

                            std::string tId = "T-" + invId + "-" + code;
                            std::string qrCode = "QR-" + code;
                            sqlite3_stmt* tStmt = nullptr;
                            const char* qTick =
                                "INSERT INTO tickets (maVe, maHoaDon, maSuatChieu, maGhe, giaVeThucTe, maQRCode, trangThaiSuDung) "
                                "VALUES (?, ?, ?, ?, ?, ?, 'ChuaCheckIn');";
                            if (sqlite3_prepare_v2(dbConn, qTick, -1, &tStmt, nullptr) == SQLITE_OK) {
                                sqlite3_bind_text(tStmt, 1, tId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(tStmt, 2, invId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(tStmt, 3, currentShowtimeId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(tStmt, 4, code.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_double(tStmt, 5, static_cast<double>(ticketPrice));
                                sqlite3_bind_text(tStmt, 6, qrCode.c_str(), -1, SQLITE_TRANSIENT);
                                if (sqlite3_step(tStmt) != SQLITE_DONE) {
                                    txOk = false;
                                    txError = std::string("Lỗi lưu vé ghế ") + code + ": " + sqlite3_errmsg(dbConn);
                                }
                                sqlite3_finalize(tStmt);
                            } else {
                                txOk = false;
                                txError = std::string("Lỗi chuẩn bị lưu vé: ") + sqlite3_errmsg(dbConn);
                            }

                            if (txOk) {
                                sqlite3_stmt* sStmt = nullptr;
                                const char* qStat = "INSERT OR REPLACE INTO seat_status (maSuatChieu, maGhe, trangThai) VALUES (?, ?, 'DaDat');";
                                if (sqlite3_prepare_v2(dbConn, qStat, -1, &sStmt, nullptr) == SQLITE_OK) {
                                    sqlite3_bind_text(sStmt, 1, currentShowtimeId.c_str(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_text(sStmt, 2, code.c_str(), -1, SQLITE_TRANSIENT);
                                    if (sqlite3_step(sStmt) != SQLITE_DONE) {
                                        txOk = false;
                                        txError = std::string("Lỗi cập nhật trạng thái ghế ") + code + ": " + sqlite3_errmsg(dbConn);
                                    }
                                    sqlite3_finalize(sStmt);
                                } else {
                                    txOk = false;
                                    txError = std::string("Lỗi chuẩn bị cập nhật ghế: ") + sqlite3_errmsg(dbConn);
                                }
                            }
                        }

                        // 3. Insert F&B items (grouped by maMatHang so PRIMARY KEY (maHoaDon, maMatHang) never conflicts)
                        if (txOk && !posSelectedFnb.empty()) {
                            struct AggFnb {
                                std::string id;
                                std::string name;
                                int qty = 0;
                                long long unitPrice = 0;
                                long long lineTotal = 0;
                            };
                            std::vector<AggFnb> aggFnb;
                            for (size_t i = 0; i < posSelectedFnb.size(); ++i) {
                                const auto& f = posSelectedFnb[i];
                                std::string realFbId = "FB_POS";
                                for (const auto& fbItem : fnbList) {
                                    if (fbItem.getTenMatHang() == f.first) {
                                        realFbId = fbItem.getMaMatHang();
                                        break;
                                    }
                                }
                                long long fnbPrice = static_cast<long long>(std::round(f.second));
                                bool merged = false;
                                for (auto& a : aggFnb) {
                                    if (a.id == realFbId) {
                                        a.qty += 1;
                                        a.lineTotal += fnbPrice;
                                        merged = true;
                                        break;
                                    }
                                }
                                if (!merged) {
                                    aggFnb.push_back({realFbId, f.first, 1, fnbPrice, fnbPrice});
                                }
                            }

                            for (const auto& a : aggFnb) {
                                if (!txOk) break;
                                sqlite3_stmt* fbStmt = nullptr;
                                const char* qFb =
                                    "INSERT INTO invoice_fb_items (maHoaDon, maMatHang, tenMatHangTaiThoiDiem, soLuong, donGiaTaiThoiDiem, thanhTien) "
                                    "VALUES (?, ?, ?, ?, ?, ?);";
                                if (sqlite3_prepare_v2(dbConn, qFb, -1, &fbStmt, nullptr) == SQLITE_OK) {
                                    sqlite3_bind_text(fbStmt, 1, invId.c_str(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_text(fbStmt, 2, a.id.c_str(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_text(fbStmt, 3, a.name.c_str(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_int(fbStmt, 4, a.qty);
                                    sqlite3_bind_double(fbStmt, 5, static_cast<double>(a.unitPrice));
                                    sqlite3_bind_double(fbStmt, 6, static_cast<double>(a.lineTotal));
                                    if (sqlite3_step(fbStmt) != SQLITE_DONE) {
                                        txOk = false;
                                        txError = std::string("Lỗi lưu món F&B: ") + sqlite3_errmsg(dbConn);
                                    }
                                    sqlite3_finalize(fbStmt);
                                } else {
                                    txOk = false;
                                    txError = std::string("Lỗi chuẩn bị lưu F&B: ") + sqlite3_errmsg(dbConn);
                                }
                            }
                        }

                        // 4. Loyalty points (atomic with invoice, strictly ONCE per invoice, ONLY for valid member)
                        if (txOk && !posMemberId.empty()) {
                            bool alreadyEarnedForInv = false;
                            sqlite3_stmt* dupStmt = nullptr;
                            std::string invPattern = "%hóa đơn " + invId + "%";
                            if (sqlite3_prepare_v2(dbConn, "SELECT 1 FROM customer_points_history WHERE maKhachHang = ? AND loaiGiaoDich = 'TichDiem' AND (maHoaDon = ? OR noiDung LIKE ?) LIMIT 1;", -1, &dupStmt, nullptr) == SQLITE_OK) {
                                sqlite3_bind_text(dupStmt, 1, posMemberId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(dupStmt, 2, invId.c_str(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(dupStmt, 3, invPattern.c_str(), -1, SQLITE_TRANSIENT);
                                if (sqlite3_step(dupStmt) == SQLITE_ROW) alreadyEarnedForInv = true;
                                sqlite3_finalize(dupStmt);
                            }

                            if (!alreadyEarnedForInv) {
                                int redeemedPts = redeemedPtsActual;
                                int addedPts = static_cast<int>(std::round(static_cast<double>(grandTotalInt) / 10000.0));
                                int netDelta = addedPts - redeemedPts;

                                sqlite3_stmt* updCustStmt = nullptr;
                                const char* qUpd =
                                    "UPDATE customers SET diemTichLuy = MAX(0, diemTichLuy + ?), tongChiTieu = tongChiTieu + ? WHERE maKhachHang = ?;";
                                if (sqlite3_prepare_v2(dbConn, qUpd, -1, &updCustStmt, nullptr) == SQLITE_OK) {
                                    sqlite3_bind_int(updCustStmt, 1, netDelta);
                                    sqlite3_bind_double(updCustStmt, 2, static_cast<double>(grandTotalInt));
                                    sqlite3_bind_text(updCustStmt, 3, posMemberId.c_str(), -1, SQLITE_TRANSIENT);
                                    if (sqlite3_step(updCustStmt) != SQLITE_DONE || sqlite3_changes(dbConn) != 1) {
                                        txOk = false;
                                        txError = std::string("Lỗi cập nhật điểm khách hàng: ") + sqlite3_errmsg(dbConn);
                                    }
                                    sqlite3_finalize(updCustStmt);
                                } else {
                                    txOk = false;
                                    txError = std::string("Lỗi chuẩn bị cập nhật điểm: ") + sqlite3_errmsg(dbConn);
                                }

                                auto insertPointHist = [&](const char* loai, int pts, const std::string& content, std::string* outGdId = nullptr) -> bool {
                                    std::string gdHistId = generateNextSeqId(dbConn, "GD", {
                                        "SELECT maGiaoDichDiem FROM customer_points_history WHERE maGiaoDichDiem LIKE 'GD%';"
                                    });
                                    sqlite3_stmt* hStmt = nullptr;
                                    const char* qHist =
                                        "INSERT INTO customer_points_history (maGiaoDichDiem, maKhachHang, loaiGiaoDich, soDiem, noiDung, thoiGian, maHoaDon) "
                                        "VALUES (?, ?, ?, ?, ?, ?, ?);";
                                    bool ok = false;
                                    if (sqlite3_prepare_v2(dbConn, qHist, -1, &hStmt, nullptr) == SQLITE_OK) {
                                        sqlite3_bind_text(hStmt, 1, gdHistId.c_str(), -1, SQLITE_TRANSIENT);
                                        sqlite3_bind_text(hStmt, 2, posMemberId.c_str(), -1, SQLITE_TRANSIENT);
                                        sqlite3_bind_text(hStmt, 3, loai, -1, SQLITE_TRANSIENT);
                                        sqlite3_bind_int(hStmt, 4, pts);
                                        sqlite3_bind_text(hStmt, 5, content.c_str(), -1, SQLITE_TRANSIENT);
                                        sqlite3_bind_text(hStmt, 6, tBuf, -1, SQLITE_TRANSIENT);
                                        sqlite3_bind_text(hStmt, 7, invId.c_str(), -1, SQLITE_TRANSIENT);
                                        ok = (sqlite3_step(hStmt) == SQLITE_DONE);
                                        if (!ok) txError = std::string("Lỗi lưu lịch sử điểm: ") + sqlite3_errmsg(dbConn);
                                        sqlite3_finalize(hStmt);
                                    } else {
                                        txError = std::string("Lỗi chuẩn bị lưu lịch sử điểm: ") + sqlite3_errmsg(dbConn);
                                    }
                                    if (ok && outGdId) *outGdId = gdHistId;
                                    return ok;
                                };

                                if (txOk && redeemedPts > 0) {
                                    std::string redeemGdId;
                                    txOk = insertPointHist("DoiDiem", redeemedPts, "Quy đổi điểm cho hóa đơn " + invId, &redeemGdId);
                                    if (txOk) {
                                        sqlite3_stmt* prStmt = nullptr;
                                        const char* qPr =
                                            "INSERT INTO invoice_point_redemptions (maHoaDon, maKhachHang, maGiaoDichDiem, soDiemDaDung, soTienGiam, thoiDiemApDung) "
                                            "VALUES (?, ?, ?, ?, ?, ?);";
                                        if (sqlite3_prepare_v2(dbConn, qPr, -1, &prStmt, nullptr) == SQLITE_OK) {
                                            sqlite3_bind_text(prStmt, 1, invId.c_str(), -1, SQLITE_TRANSIENT);
                                            sqlite3_bind_text(prStmt, 2, posMemberId.c_str(), -1, SQLITE_TRANSIENT);
                                            sqlite3_bind_text(prStmt, 3, redeemGdId.c_str(), -1, SQLITE_TRANSIENT);
                                            sqlite3_bind_int(prStmt, 4, redeemedPts);
                                            sqlite3_bind_double(prStmt, 5, static_cast<double>(pointDiscInt));
                                            sqlite3_bind_text(prStmt, 6, tBuf, -1, SQLITE_TRANSIENT);
                                            if (sqlite3_step(prStmt) != SQLITE_DONE) {
                                                txOk = false;
                                                txError = std::string("Lỗi lưu liên kết quy đổi điểm hóa đơn: ") + sqlite3_errmsg(dbConn);
                                            }
                                            sqlite3_finalize(prStmt);
                                        } else {
                                            txOk = false;
                                            txError = std::string("Lỗi chuẩn bị lưu liên kết quy đổi điểm: ") + sqlite3_errmsg(dbConn);
                                        }
                                    }
                                    if (txOk) redeemedPtsCommitted = redeemedPts;
                                }
                                if (txOk && addedPts > 0) {
                                    txOk = insertPointHist("TichDiem", addedPts, "Tích điểm từ hóa đơn " + invId);
                                    if (txOk) earnedPtsCommitted = addedPts;
                                }
                            }
                        }

                        if (txOk) {
                            if (sqlite3_exec(dbConn, "COMMIT;", nullptr, nullptr, nullptr) == SQLITE_OK) {
                                txCommitted = true;
                            } else {
                                txError = std::string("Lỗi xác nhận giao dịch CSDL: ") + sqlite3_errmsg(dbConn);
                                sqlite3_exec(dbConn, "ROLLBACK;", nullptr, nullptr, nullptr);
                            }
                        } else {
                            sqlite3_exec(dbConn, "ROLLBACK;", nullptr, nullptr, nullptr);
                        }
                        sqlite3_close(dbConn);
                    }
                } else {
                    txError = "Không thể mở cơ sở dữ liệu DATA/cinema.db.";
                    if (dbConn) sqlite3_close(dbConn);
                }

                if (!txCommitted) {
                    if (confirmPopup) {
                        confirmPopup->show(
                            "THANH TOÁN THẤT BẠI",
                            (txError.empty() ? "Không thể lưu giao dịch thanh toán vào CSDL." : txError) + "\nĐơn hàng và điểm hội viên chưa bị thay đổi.",
                            ButtonStyle::Danger,
                            "Đóng",
                            ""
                        );
                    }
                    return;
                }

                // Sync in-memory customer list from SQLite for CRM consistency
                if (!posMemberId.empty()) {
                    customerList.clear();
                    db.docDanhSachUsers(customerList);
                }

                // Mark visual seats as booked
                for (auto& s : currentSeats) {
                    for (const auto& c : selectedSeatCodes) {
                        if (s.maGhe == c) {
                            s.isSelected = false;
                            s.trangThai = "DaDat";
                            break;
                        }
                    }
                }

                ActivityLog::ghiNhan(currentUserId, currentUserRole, "XUAT_VE_POS",
                                     "Bán " + std::to_string(selectedSeatCodes.size()) + " vé (" + invId + " / " + payTxnId + "), tổng: " + formatVND(posGrandTotal));

                std::string ptsSummary;
                if (!posMemberId.empty() && earnedPtsCommitted > 0) {
                    ptsSummary = "\nĐiểm tích lũy cộng thêm: +" + std::to_string(earnedPtsCommitted) + " điểm";
                }

                selectedSeatCodes.clear();
                posSelectedFnb.clear();
                posPaymentMethod = -1;
                posCashGivenAmount = 0.0;
                posCustomCashEdited = false;
                if (inputPosCashGiven) inputPosCashGiven->setText("");
                posVoucherApplied = false;
                posVoucherCode = "";
                if (inputPosVoucher) inputPosVoucher->setText("");
                if (btnPosApplyVoucher) {
                    btnPosApplyVoucher->setText("Áp dụng");
                    btnPosApplyVoucher->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
                }
                posMemberId = "";
                posMemberName = "";
                posMemberTier = "";
                posMemberPoints = 0;
                posRedeemedPoints = 0;
                posPointsDiscount = 0.0;
                if (inputPosMemberPhone) inputPosMemberPhone->setText("");
                recalculatePosTotals();

                if (confirmPopup) {
                    confirmPopup->show(
                        "THANH TOÁN & IN VÉ THÀNH CÔNG",
                        "Hóa đơn " + invId + " (Mã GD: " + payTxnId + ") đã được lưu thành công!" + ptsSummary + "\nVé xem phim và hóa đơn F&B đã được in tại quầy.",
                        ButtonStyle::Primary,
                        "Hoàn tất",
                        ""
                    );
                }
            });
        }
    });

    btnPosPrintProforma.reset();

    btnPosCancel = std::make_unique<RoundRectButton>(
        "Hủy đơn",
        sf::Vector2f(rightStartX + 14.f + 292.f + 12.f, 858.f),
        sf::Vector2f(118.f, 44.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnPosCancel->setFontSize(Theme::scaleFont(15));
    btnPosCancel->setCustomColors(
        sf::Color(254, 226, 226),
        sf::Color(254, 202, 202),
        sf::Color(252, 165, 165),
        sf::Color(241, 245, 249)
    );
    btnPosCancel->setTextColor(sf::Color(220, 38, 38));
    btnPosCancel->setOnClick([this]() {
        for (auto& s : currentSeats) s.isSelected = false;
        selectedSeatCodes.clear();
        posSelectedFnb.clear();
        posPaymentMethod = -1;
        posCashGivenAmount = 0.0;
        posCustomCashEdited = false;
        if (inputPosCashGiven) inputPosCashGiven->setText("");
        posVoucherApplied = false;
        posVoucherCode = "";
        if (inputPosVoucher) inputPosVoucher->setText("");
        if (btnPosApplyVoucher) {
            btnPosApplyVoucher->setText("Áp dụng");
            btnPosApplyVoucher->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
        }
        posMemberId = "";
        posMemberName = "";
        posMemberTier = "";
        posMemberPoints = 0;
        posRedeemedPoints = 0;
        posPointsDiscount = 0.0;
        if (inputPosMemberPhone) inputPosMemberPhone->setText("");
        recalculatePosTotals();
    });

    refreshSeatsForShowtime(currentShowtimeId);
    recalculatePosTotals();
}

void CinemaUIApp::refreshSeatsForShowtime(const std::string& maSuatChieu) {
    currentSeats.clear();
    currentSeatPricesById.clear();
    selectedSeatCodes.clear();

    if (maSuatChieu.empty()) {
        recalculatePosTotals();
        return;
    }

    // Determine target room, showtime date and base price from showtimeList
    std::string roomId = "";
    std::string stDateStr = posSelectedDateStr;
    double basePrice = 75000.0;
    for (const auto& st : showtimeList) {
        if (st.getMaSuatChieu() == maSuatChieu) {
            roomId = st.getMaPhong();
            if (!st.getNgayChieu().empty()) stDateStr = st.getNgayChieu();
            if (st.getGiaVeCoBan() > 0.0) basePrice = st.getGiaVeCoBan();
            break;
        }
    }
    if (roomId.empty()) roomId = "R01";
    std::string dowName = getDayOfWeekNameVN(stDateStr);
    bool isWeekendShow = (dowName == "Thứ Sáu" || dowName == "Thứ Bảy" || dowName == "Chủ Nhật");

    double stdPrice = basePrice > 0.0 ? basePrice : 75000.0;
    double vipPrice = stdPrice + 15000.0;
    double swPrice = stdPrice * 2.0 + 10000.0;
    for (const auto& st : seatTypeList) {
        if (st.tenLoai == "Standard") stdPrice = st.donGia;
        else if (st.tenLoai == "VIP") vipPrice = st.donGia;
        else if (st.tenLoai == "Sweetbox" || st.tenLoai == "Couple") swPrice = st.donGia;
    }

    // Read booked tickets & seat_status for this showtime from SQLite
    std::set<std::string> bookedSeats;
    sqlite3* dbPtr = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbPtr) == SQLITE_OK) {
        std::string q1 = "SELECT maGhe FROM tickets WHERE maSuatChieu='" + maSuatChieu + "';";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(dbPtr, q1.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* g = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                if (g && g[0] != '\0') bookedSeats.insert(g);
            }
            sqlite3_finalize(stmt);
        }
        std::string q2 = "SELECT maGhe FROM seat_status WHERE maSuatChieu='" + maSuatChieu + "' AND trangThai='DaDat';";
        if (sqlite3_prepare_v2(dbPtr, q2.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* g = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                if (g && g[0] != '\0') bookedSeats.insert(g);
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(dbPtr);
    }

    // Collect seats for target roomId from allSeats
    std::vector<Seat> roomSeats;
    for (const auto& s : allSeats) {
        if (s.getMaPhong() == roomId) {
            roomSeats.push_back(s);
        }
    }

    // If allSeats has no seats for this room, query SQLite table seats
    if (roomSeats.empty()) {
        if (sqlite3_open("DATA/cinema.db", &dbPtr) == SQLITE_OK) {
            std::string qs = "SELECT maGhe, maPhong, loaiGhe, donGiaGhe FROM seats WHERE maPhong='" + roomId + "';";
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(dbPtr, qs.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char* mg = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                    const char* mp = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                    const char* lg = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                    double dg = sqlite3_column_double(stmt, 3);
                    roomSeats.push_back(Seat(mg ? mg : "", mp ? mp : "", lg ? lg : "Standard", dg, "Trong"));
                }
                sqlite3_finalize(stmt);
            }
            sqlite3_close(dbPtr);
        }
    }

    // Structure for seat positioning
    struct RoomParsedSeat {
        std::string maGhe;
        char rowChar;
        int colStart;
        int colEnd;
        std::string loaiGhe;
        double donGia;
        bool isBooked;
    };

    auto parseSeatCode = [](const std::string& rawCode, char& rc, int& c1, int& c2) -> bool {
        std::string code;
        for (char ch : rawCode) {
            if (!std::isspace(static_cast<unsigned char>(ch))) code.push_back(ch);
        }
        if (code.size() < 2 || !std::isalpha(static_cast<unsigned char>(code[0]))) return false;

        size_t alphaLen = 0;
        std::string prefix;
        while (alphaLen < code.size() && std::isalpha(static_cast<unsigned char>(code[alphaLen]))) {
            prefix.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(code[alphaLen]))));
            ++alphaLen;
        }
        if (alphaLen == 0 || alphaLen >= code.size()) return false;

        if (prefix == "VIP") {
            rc = 'V';
        } else if (prefix == "SW") {
            rc = 'S';
        } else if (prefix.size() == 1) {
            rc = prefix[0];
        } else {
            return false;
        }

        std::string rest = code.substr(alphaLen);
        size_t dashPos = rest.find('-');
        if (dashPos == std::string::npos) {
            int a = 0;
            char extra = 0;
            if (std::sscanf(rest.c_str(), "%d%c", &a, &extra) != 1 || a <= 0) return false;
            c1 = c2 = a;
            return true;
        }

        std::string leftPart = rest.substr(0, dashPos);
        std::string rightPart = rest.substr(dashPos + 1);
        size_t rightAlpha = 0;
        std::string rightPrefix;
        while (rightAlpha < rightPart.size() && std::isalpha(static_cast<unsigned char>(rightPart[rightAlpha]))) {
            rightPrefix.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(rightPart[rightAlpha]))));
            ++rightAlpha;
        }
        if (!rightPrefix.empty()) {
            if (rightPrefix != prefix) return false;
            rightPart = rightPart.substr(rightAlpha);
        }

        int a = 0, b = 0;
        char extra1 = 0, extra2 = 0;
        if (std::sscanf(leftPart.c_str(), "%d%c", &a, &extra1) != 1 ||
            std::sscanf(rightPart.c_str(), "%d%c", &b, &extra2) != 1 ||
            a <= 0 || b < a) {
            return false;
        }
        c1 = a;
        c2 = b;
        return true;
    };

    std::map<char, std::vector<RoomParsedSeat>> rowsMap;
    for (const auto& s : roomSeats) {
        char rc = 'A';
        int c1 = 1, c2 = 1;
        if (parseSeatCode(s.getMaGhe(), rc, c1, c2)) {
            bool typeActive = true;
            double configuredTypePrice = 0.0;
            for (const auto& st : seatTypeList) {
                if (st.tenLoai == s.getLoaiGhe()) {
                    typeActive = st.kichHoatBan;
                    configuredTypePrice = st.donGia;
                    break;
                }
            }
            // Do not allow selling seat types that have been deactivated in Seat Management
            if (!typeActive) continue;

            bool booked = (bookedSeats.count(s.getMaGhe()) > 0);
            double seatPrice = s.getDonGiaGhe();
            if (configuredTypePrice > 0.0) {
                seatPrice = configuredTypePrice;
            } else if (seatPrice <= 0.0) {
                if (s.getLoaiGhe() == "VIP") seatPrice = vipPrice;
                else if (s.getLoaiGhe() == "Sweetbox" || s.getLoaiGhe() == "Couple") seatPrice = swPrice;
                else seatPrice = stdPrice;
            }
            // Apply +15.000 VND weekend surcharge (Fri, Sat, Sun)
            if (isWeekendShow) {
                seatPrice += 15000.0;
            }
            rowsMap[rc].push_back({s.getMaGhe(), rc, c1, c2, s.getLoaiGhe(), seatPrice, booked});
        }
    }

    // Sort rows ascending: 'A' nearest to screen, followed by 'B', 'C'...
    std::vector<char> rowOrder;
    for (const auto& kv : rowsMap) rowOrder.push_back(kv.first);
    std::sort(rowOrder.begin(), rowOrder.end());

    int maxCols = 1;
    for (auto& kv : rowsMap) {
        std::sort(kv.second.begin(), kv.second.end(), [](const RoomParsedSeat& a, const RoomParsedSeat& b) {
            return a.colStart < b.colStart;
        });
        int count = static_cast<int>(kv.second.size());
        if (count > maxCols) maxCols = count;
    }

    float leftColX = sidebarWidth + 14.f; // 264.f
    float leftColW = 948.f;
    float startGridY = 448.f;

    int numRows = static_cast<int>(rowOrder.size());
    float seatW = 42.f;
    float seatH = 36.f;
    float gapX = 8.f;
    float gapY = 10.f;

    if (maxCols <= 4) {
        seatW = 60.f; seatH = 46.f; gapX = 14.f; gapY = 16.f;
    } else if (maxCols <= 6) {
        seatW = 52.f; seatH = 42.f; gapX = 12.f; gapY = 14.f;
    } else if (maxCols <= 10) {
        seatW = 44.f; seatH = 36.f; gapX = 8.f; gapY = 10.f;
    } else if (maxCols <= 15) {
        seatW = 36.f; seatH = 30.f; gapX = 6.f; gapY = 7.f;
    } else {
        seatW = 30.f; seatH = 26.f; gapX = 5.f; gapY = 6.f;
    }

    if (numRows > 8) {
        seatH = std::min(seatH, 28.f);
        gapY = std::min(gapY, 6.f);
    }

    for (int r = 0; r < numRows; ++r) {
        char rc = rowOrder[r];
        const auto& rSeats = rowsMap[rc];
        float rowY = startGridY + static_cast<float>(r) * (seatH + gapY);

        float rowTotalW = 0.f;
        for (size_t i = 0; i < rSeats.size(); ++i) {
            bool isCouple = (rSeats[i].colEnd > rSeats[i].colStart || rSeats[i].loaiGhe == "Sweetbox" || rSeats[i].loaiGhe == "Couple");
            float curW = isCouple ? (2.f * seatW + gapX) : seatW;
            rowTotalW += curW;
            if (i + 1 < rSeats.size()) rowTotalW += gapX;
        }

        float rowStartX = leftColX + (leftColW - rowTotalW) / 2.0f;
        float curX = rowStartX;

        for (size_t i = 0; i < rSeats.size(); ++i) {
            const auto& ps = rSeats[i];
            bool isCouple = (ps.colEnd > ps.colStart || ps.loaiGhe == "Sweetbox" || ps.loaiGhe == "Couple");
            float curW = isCouple ? (2.f * seatW + gapX) : seatW;

            VisualSeat vs;
            vs.maGhe = ps.maGhe;
            vs.isSelected = false;
            vs.trangThai = ps.isBooked ? "DaDat" : "Trong";
            vs.loaiGhe = ps.loaiGhe;
            vs.donGia = ps.donGia;
            vs.position = sf::Vector2f(curX, rowY);
            vs.size = sf::Vector2f(curW, seatH);

            currentSeats.push_back(vs);
            currentSeatPricesById.emplace(vs.maGhe, vs.donGia);
            curX += curW + gapX;
        }
    }

    recalculatePosTotals();
}

void CinemaUIApp::renderSeatBookingView() {
    float contentAreaW = 1728.f - sidebarWidth;
    float contentAreaH = 972.f;

    if (posCustomCashEdited && inputPosCashGiven) {
        posCashGivenAmount = parseDigitsToDouble(inputPosCashGiven->getText());
    }

    // Background Canvas
    sf::RectangleShape posBg(sf::Vector2f(contentAreaW, contentAreaH));
    posBg.setPosition(sidebarWidth, 0.f);
    posBg.setFillColor(sf::Color(241, 245, 249)); // #f1f5f9
    window.draw(posBg);

    // POS Font Scale (+25% readability while keeping all containers/positions intact)
    auto scalePosFont = [](unsigned int sz) -> unsigned int {
        return static_cast<unsigned int>(std::round(static_cast<float>(sz * Theme::scaleFont(1)) * 1.24f));
    };

    auto drawTxt = [&](const std::string& text, float x, float y, unsigned int size, const sf::Color& color, bool bold = false) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scalePosFont(size));
        t.setFillColor(color);
        if (bold) t.setStyle(sf::Text::Bold);
        t.setString(toSfString(text));
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawRightTxt = [&](const std::string& text, float rightX, float y, unsigned int size, const sf::Color& color, bool bold = false) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scalePosFont(size));
        t.setFillColor(color);
        if (bold) t.setStyle(sf::Text::Bold);
        t.setString(toSfString(text));
        sf::FloatRect b = t.getLocalBounds();
        t.setPosition(std::round(rightX - b.width - b.left), std::round(y));
        window.draw(t);
    };

    auto drawCenteredTxt = [&](const std::string& text, float cx, float cy, unsigned int size, const sf::Color& color, bool bold = false) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scalePosFont(size));
        t.setFillColor(color);
        if (bold) t.setStyle(sf::Text::Bold);
        t.setString(toSfString(text));
        sf::FloatRect b = t.getLocalBounds();
        t.setPosition(std::round(cx - b.width / 2.f - b.left), std::round(cy - b.height / 2.f - b.top));
        window.draw(t);
    };

    // ==========================================
    // 1. TOP HEADER BAR (White Card Header)
    // ==========================================
    float headerH = 62.f;
    sf::RectangleShape topBar(sf::Vector2f(contentAreaW, headerH));
    topBar.setPosition(sidebarWidth, 0.f);
    topBar.setFillColor(sf::Color::White);
    window.draw(topBar);

    sf::RectangleShape topBarBorder(sf::Vector2f(contentAreaW, 1.f));
    topBarBorder.setPosition(sidebarWidth, headerH - 1.f);
    topBarBorder.setFillColor(sf::Color(226, 232, 240));
    window.draw(topBarBorder);

    // Blue POS Terminal Icon
    float iconX = sidebarWidth + 16.f;
    RoundedRectRenderer::render(window, sf::Vector2f(iconX, 13.f), sf::Vector2f(36.f, 36.f), 8.f, sf::Color(2, 132, 199));
    RoundedRectRenderer::render(window, sf::Vector2f(iconX + 8.f, 20.f), sf::Vector2f(20.f, 14.f), 2.f, sf::Color::White);
    RoundedRectRenderer::render(window, sf::Vector2f(iconX + 10.f, 22.f), sf::Vector2f(16.f, 10.f), 1.f, sf::Color(2, 132, 199));
    sf::RectangleShape standBar(sf::Vector2f(12.f, 3.f));
    standBar.setPosition(iconX + 12.f, 36.f);
    standBar.setFillColor(sf::Color::White);
    window.draw(standBar);

    // Header Title & Online Status Pill on left
    drawTxt("BÁN VÉ – POS (QUẦY NHÂN VIÊN)", sidebarWidth + 62.f, 19.f, 14, sf::Color(15, 23, 42), true);

    float pillX = sidebarWidth + 368.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(pillX, 16.f),
        sf::Vector2f(188.f, 30.f),
        15.f,
        sf::Color(236, 253, 245),
        1.f,
        sf::Color(167, 243, 208)
    );
    sf::CircleShape greenDot(4.f);
    greenDot.setFillColor(sf::Color(16, 185, 129));
    greenDot.setPosition(pillX + 12.f, 27.f);
    window.draw(greenDot);
    drawTxt("HỆ THỐNG TRỰC TUYẾN", pillX + 26.f, 23.f, 10, sf::Color(5, 150, 105), true);

    // Right-aligned info cluster (ends cleanly at pageRight = 1676.f, no Refresh/Logout buttons)
    float pageRight = 1676.f;

    // Live Digital Clock Box (flush right at pageRight)
    std::time_t nowT = std::time(nullptr);
    char clockBuf[16];
    std::strftime(clockBuf, sizeof(clockBuf), "%H : %M : %S", std::localtime(&nowT));
    float clkW = 112.f;
    float clkX = pageRight - clkW;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(clkX, 14.f),
        sf::Vector2f(clkW, 34.f),
        6.f,
        sf::Color(240, 249, 255),
        1.f,
        sf::Color(186, 230, 253)
    );
    drawCenteredTxt(clockBuf, clkX + clkW * 0.5f, 31.f, 12, sf::Color(3, 105, 161), true);

    // Cashier Info
    std::string cashierName = !currentUserName.empty() ? currentUserName : (currentUserId == "U002" ? "Phạm Như Anh Thư" : (currentUserId == "U001" ? "Lê Minh Tuấn" : "Nguyễn Văn A"));
    for (const auto& u : staffUserList) {
        if (u.maNguoiDung == currentUserId && !u.hoTen.empty()) {
            cashierName = u.hoTen;
            break;
        }
    }
    float cashX = clkX - 196.f;
    drawTxt("Thu ngân:", cashX, 11.f, 10, sf::Color(71, 85, 105));
    drawTxt(cashierName, cashX, 30.f, 11, sf::Color(2, 132, 199), true);

    sf::RectangleShape div2(sf::Vector2f(1.f, 30.f));
    div2.setPosition(cashX - 14.f, 16.f);
    div2.setFillColor(sf::Color(226, 232, 240));
    window.draw(div2);

    // Shift Info
    float shiftX = cashX - 116.f;
    drawTxt("Ca: Sáng", shiftX, 11.f, 10, sf::Color(217, 119, 6), true);
    drawTxt("(Quầy 01)", shiftX, 30.f, 10, sf::Color(217, 119, 6));

    sf::RectangleShape div1(sf::Vector2f(1.f, 30.f));
    div1.setPosition(shiftX - 14.f, 16.f);
    div1.setFillColor(sf::Color(226, 232, 240));
    window.draw(div1);

    // Date Info in Header
    float hDateX = shiftX - 198.f;
    RoundedRectRenderer::render(window, sf::Vector2f(hDateX, 22.f), sf::Vector2f(16.f, 16.f), 3.f, sf::Color(241, 245, 249), 1.f, sf::Color(148, 163, 184));
    sf::RectangleShape calTop(sf::Vector2f(16.f, 4.f));
    calTop.setPosition(hDateX, 22.f);
    calTop.setFillColor(sf::Color(100, 116, 139));
    window.draw(calTop);

    std::string dispHeaderDate = posSelectedDateStr.empty() ? getRealTimeTodayStr() : posSelectedDateStr;
    std::string dispHeaderDay = "";
    if (dispHeaderDate == getRealTimeTodayStr()) {
        dispHeaderDay = "Hôm nay, " + getDayOfWeekNameVN(dispHeaderDate);
    } else {
        dispHeaderDay = getDayOfWeekNameVN(dispHeaderDate);
    }

    drawTxt(dispHeaderDay, hDateX + 24.f, 11.f, 10, sf::Color(71, 85, 105));
    drawTxt(dispHeaderDate, hDateX + 24.f, 30.f, 11, sf::Color(15, 23, 42), true);

    // ==========================================
    // 2. LEFT COLUMN: FILTER BAR + SEAT MATRIX
    // ==========================================
    float leftColX = sidebarWidth + 14.f;            // 264.f
    float leftColW = 948.f;                          // 264..1212
    float rightStartX = leftColX + leftColW + 14.f;  // 1226.f
    float rightW = 450.f;                            // 1226..1676

    // Main Left Card (y = 74.f, h = 818.f -> 74.f to 892.f)
    float mainCardY = 74.f;
    float mainCardH = 818.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(leftColX, mainCardY),
        sf::Vector2f(leftColW, mainCardH),
        10.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    // ------------------------------------------
    // 2.1 ROW 1: NGÀY (y = 86.f, h = 38.f)
    // ------------------------------------------
    float dateRowY = 86.f;
    drawTxt("NGÀY:", leftColX + 18.f, dateRowY + 10.f, 11, sf::Color(71, 85, 105), true);

    int maxVisibleDates = 5;
    int totalDates = static_cast<int>(posAvailableDates.size());
    if (posDateScrollOffset > std::max(0, totalDates - maxVisibleDates)) {
        posDateScrollOffset = std::max(0, totalDates - maxVisibleDates);
    }

    float dateStartX = leftColX + 82.f;
    float dateBtnW = 144.f;
    float dateBtnH = 38.f;
    float dateGap = 10.f;

    for (int i = 0; i < maxVisibleDates && (posDateScrollOffset + i) < totalDates; ++i) {
        int dIdx = posDateScrollOffset + i;
        std::string dStr = posAvailableDates[dIdx];
        bool isSel = (dStr == posSelectedDateStr);

        float bx = dateStartX + static_cast<float>(i) * (dateBtnW + dateGap);
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(bx, dateRowY),
            sf::Vector2f(dateBtnW, dateBtnH),
            7.f,
            isSel ? sf::Color(2, 132, 199) : sf::Color::White,
            1.f,
            isSel ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225)
        );
        std::string pillLabel = formatDatePillLabel(dStr, dIdx);
        drawCenteredTxt(pillLabel, bx + dateBtnW / 2.f, dateRowY + dateBtnH / 2.f, 11, isSel ? sf::Color::White : sf::Color(51, 65, 85), isSel);
    }

    // Scroll Arrows for NGÀY with clear separation from the date pills
    if (totalDates > maxVisibleDates) {
        float arrX = leftColX + leftColW - 70.f;
        RoundedRectRenderer::render(window, sf::Vector2f(arrX, dateRowY + 5.f), sf::Vector2f(26.f, 28.f), 5.f, sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt("<", arrX + 13.f, dateRowY + 19.f, 12, sf::Color(71, 85, 105), true);
        RoundedRectRenderer::render(window, sf::Vector2f(arrX + 32.f, dateRowY + 5.f), sf::Vector2f(26.f, 28.f), 5.f, sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt(">", arrX + 45.f, dateRowY + 19.f, 12, sf::Color(71, 85, 105), true);
    }

    // ------------------------------------------
    // 2.2 ROW 2: PHIM (y = 134.f, h = 54.f)
    // ------------------------------------------
    float movieRowY = 134.f;
    drawTxt("PHIM:", leftColX + 18.f, movieRowY + 18.f, 11, sf::Color(71, 85, 105), true);

    int maxVisibleMovies = 4;
    int totalMovies = static_cast<int>(posAvailableMovieIds.size());
    if (posMovieScrollOffset > std::max(0, totalMovies - maxVisibleMovies)) {
        posMovieScrollOffset = std::max(0, totalMovies - maxVisibleMovies);
    }

    float movieStartX = leftColX + 82.f;
    float movieCardW = 196.f;
    float movieCardH = 54.f;
    float movieGap = 10.f;

    if (totalMovies == 0) {
        drawTxt("Không có phim nào có suất chiếu trong ngày đã chọn (" + posSelectedDateStr + ")", movieStartX, movieRowY + 18.f, 11, sf::Color(100, 116, 139));
    }

    for (int i = 0; i < maxVisibleMovies && (posMovieScrollOffset + i) < totalMovies; ++i) {
        int mIdx = posMovieScrollOffset + i;
        std::string mId = posAvailableMovieIds[mIdx];
        bool isSel = (mId == posSelectedMovieId);

        std::string mTitle = mId;
        int mDur = 120;
        int mAge = 13;
        for (const auto& m : movieList) {
            if (m.getMaPhim() == mId) {
                mTitle = m.getTenPhim();
                mDur = m.getThoiLuong();
                mAge = m.getNhanDoTuoi();
                break;
            }
        }

        float mx = movieStartX + static_cast<float>(i) * (movieCardW + movieGap);
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(mx, movieRowY),
            sf::Vector2f(movieCardW, movieCardH),
            8.f,
            isSel ? sf::Color(240, 249, 255) : sf::Color::White,
            isSel ? 2.f : 1.f,
            isSel ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225)
        );

        // Generous Age Badge Sticker (36x24 so T13/T16/T18 is never cramped)
        std::string ageStr = (mAge <= 0) ? "P" : ("T" + std::to_string(mAge));
        sf::Color ageCol = sf::Color(22, 163, 74); // Green P
        if (mAge >= 16) ageCol = sf::Color(220, 38, 38); // Red T16/T18
        else if (mAge >= 13) ageCol = sf::Color(234, 88, 12); // Orange T13

        RoundedRectRenderer::render(window, sf::Vector2f(mx + 8.f, movieRowY + 15.f), sf::Vector2f(36.f, 24.f), 5.f, ageCol);
        drawCenteredTxt(ageStr, mx + 26.f, movieRowY + 27.f, 10, sf::Color::White, true);

        // Duration on the right e.g. "(190')"
        std::string durStr = "(" + std::to_string(mDur) + "')";
        drawRightTxt(durStr, mx + movieCardW - 8.f, movieRowY + 19.f, 10, sf::Color(100, 116, 139));

        // Movie Title in the middle
        float titleCenterX = mx + 48.f + (movieCardW - 96.f) * 0.5f;
        sf::String sfTitle = toSfString(mTitle);
        if (sfTitle.getSize() <= 14) {
            drawCenteredTxt(mTitle, titleCenterX, movieRowY + 27.f, 11, sf::Color(15, 23, 42), true);
        } else {
            size_t mid = mTitle.find(' ', mTitle.size() / 2);
            if (mid == std::string::npos) mid = mTitle.find(' ');
            if (mid != std::string::npos) {
                std::string line1 = mTitle.substr(0, mid);
                std::string line2 = mTitle.substr(mid + 1);
                drawCenteredTxt(line1, titleCenterX, movieRowY + 18.f, 10, sf::Color(15, 23, 42), true);
                drawCenteredTxt(line2, titleCenterX, movieRowY + 36.f, 10, sf::Color(15, 23, 42), true);
            } else {
                drawCenteredTxt(mTitle, titleCenterX, movieRowY + 27.f, 10, sf::Color(15, 23, 42), true);
            }
        }
    }

    // Scroll arrows for PHIM if > 4 movies
    if (totalMovies > maxVisibleMovies) {
        float arrX = leftColX + leftColW - 64.f;
        RoundedRectRenderer::render(window, sf::Vector2f(arrX, movieRowY + 13.f), sf::Vector2f(24.f, 28.f), 5.f, sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt("<", arrX + 12.f, movieRowY + 27.f, 12, sf::Color(71, 85, 105), true);
        RoundedRectRenderer::render(window, sf::Vector2f(arrX + 28.f, movieRowY + 13.f), sf::Vector2f(24.f, 28.f), 5.f, sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt(">", arrX + 40.f, movieRowY + 27.f, 12, sf::Color(71, 85, 105), true);
    }

    // ------------------------------------------
    // 2.3 ROW 3: SUẤT (y = 198.f, h = 62.f)
    // ------------------------------------------
    float stRowY = 198.f;
    drawTxt("SUẤT:", leftColX + 18.f, stRowY + 22.f, 11, sf::Color(71, 85, 105), true);

    float stStartX = leftColX + 82.f;
    float stCardW = 200.f;
    float stCardH = 62.f;
    float stGap = 10.f;

    int maxVisibleSt = 4;
    int totalSt = static_cast<int>(posFilteredShowtimeIds.size());

    if (totalSt == 0) {
        bool hasMaintOnly = false;
        if (!posSelectedMovieId.empty()) {
            for (const auto& st : showtimeList) {
                if (st.getNgayChieu() == posSelectedDateStr && st.getMaPhim() == posSelectedMovieId) {
                    hasMaintOnly = true;
                    break;
                }
            }
        }
        float warnBgW = leftColW - 102.f;
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(stStartX, stRowY + 12.f),
            sf::Vector2f(warnBgW, 38.f),
            8.f,
            hasMaintOnly ? sf::Color(254, 242, 242) : sf::Color(248, 250, 252),
            1.f,
            hasMaintOnly ? sf::Color(254, 202, 202) : sf::Color(226, 232, 240)
        );
        sf::Color badgeCol = hasMaintOnly ? sf::Color(220, 38, 38) : sf::Color(2, 132, 199);
        RoundedRectRenderer::render(window, sf::Vector2f(stStartX + 12.f, stRowY + 21.f), sf::Vector2f(20.f, 20.f), 10.f, badgeCol);
        drawCenteredTxt("!", stStartX + 22.f, stRowY + 31.f, 11, sf::Color::White, true);

        std::string msgStr = hasMaintOnly
            ? "Phòng chiếu của suất này đang TẠM NGƯNG BẢO TRÌ. Vui lòng chọn suất khác hoặc liên hệ Admin."
            : ("Chưa có suất chiếu khả dụng cho ngày " + posSelectedDateStr + ". Vui lòng chọn ngày khác.");
        drawTxt(msgStr, stStartX + 42.f, stRowY + 23.f, 11, hasMaintOnly ? sf::Color(185, 28, 28) : sf::Color(71, 85, 105), true);
    }

    for (int i = 0; i < maxVisibleSt && i < totalSt; ++i) {
        std::string scId = posFilteredShowtimeIds[i];
        bool isSel = (scId == currentShowtimeId);

        std::string gioBD = "09:00";
        std::string maPhong = "R01";
        for (const auto& st : showtimeList) {
            if (st.getMaSuatChieu() == scId) {
                gioBD = st.getGioBatDau();
                maPhong = st.getMaPhong();
                break;
            }
        }

        std::string loaiPhong = "Standard 2D";
        for (const auto& r : roomList) {
            if (r.getMaPhong() == maPhong) {
                if (r.getLoaiPhong() == "2D") loaiPhong = "Standard 2D";
                else if (r.getLoaiPhong() == "IMAX") loaiPhong = "IMAX 3D";
                else if (r.getLoaiPhong() == "3D") loaiPhong = "Standard 3D";
                else loaiPhong = r.getLoaiPhong();
                break;
            }
        }

        int remSeats = getPosRemainingSeats(scId);
        float sx = stStartX + static_cast<float>(i) * (stCardW + stGap);

        RoundedRectRenderer::render(
            window,
            sf::Vector2f(sx, stRowY),
            sf::Vector2f(stCardW, stCardH),
            8.f,
            isSel ? sf::Color(2, 132, 199) : sf::Color::White,
            isSel ? 1.5f : 1.f,
            isSel ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225)
        );

        // Left info inside showtime card
        drawCenteredTxt(gioBD + " - " + maPhong, sx + 64.f, stRowY + 21.f, 11, isSel ? sf::Color::White : sf::Color(15, 23, 42), true);
        drawCenteredTxt("(" + loaiPhong + ")", sx + 64.f, stRowY + 42.f, 10, isSel ? sf::Color(224, 242, 254) : sf::Color(100, 116, 139));

        // Wider remaining seats badge (64x46) so "Còn 20 ghế" is never squeezed or clipped
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(sx + 128.f, stRowY + 8.f),
            sf::Vector2f(64.f, 46.f),
            7.f,
            isSel ? sf::Color(3, 105, 161) : sf::Color(241, 245, 249),
            1.f,
            isSel ? sf::Color(7, 89, 133) : sf::Color(226, 232, 240)
        );
        drawCenteredTxt("Còn " + std::to_string(remSeats), sx + 160.f, stRowY + 22.f, 10, isSel ? sf::Color::White : sf::Color(30, 41, 59), true);
        drawCenteredTxt("ghế", sx + 160.f, stRowY + 40.f, 10, isSel ? sf::Color(224, 242, 254) : sf::Color(100, 116, 139));
    }

    // Horizontal Divider below Filters (y = 274.f)
    sf::RectangleShape filterDiv(sf::Vector2f(leftColW - 2.f, 1.f));
    filterDiv.setPosition(leftColX + 1.f, 274.f);
    filterDiv.setFillColor(sf::Color(226, 232, 240));
    window.draw(filterDiv);

    // ------------------------------------------
    // 2.4 CURVED SCREEN ARC & SEAT MATRIX
    // ------------------------------------------
    float scrCenterX = leftColX + leftColW / 2.f;
    float screenY = 300.f;

    // Draw smooth curved screen arc with subtle blue glow
    const int arcSegments = 40;
    float arcHalfW = 225.f;
    float arcCurveH = 14.f;
    for (int s = 0; s < arcSegments; ++s) {
        float t1 = static_cast<float>(s) / arcSegments;
        float t2 = static_cast<float>(s + 1) / arcSegments;
        float x1 = scrCenterX - arcHalfW + t1 * (2.f * arcHalfW);
        float x2 = scrCenterX - arcHalfW + t2 * (2.f * arcHalfW);
        float nx1 = (t1 - 0.5f) * 2.f;
        float nx2 = (t2 - 0.5f) * 2.f;
        float y1 = screenY + (nx1 * nx1) * arcCurveH;
        float y2 = screenY + (nx2 * nx2) * arcCurveH;

        // Soft blue glow below arc
        sf::ConvexShape glow;
        glow.setPointCount(4);
        glow.setPoint(0, sf::Vector2f(x1, y1));
        glow.setPoint(1, sf::Vector2f(x2, y2));
        glow.setPoint(2, sf::Vector2f(x2, y2 + 12.f));
        glow.setPoint(3, sf::Vector2f(x1, y1 + 12.f));
        glow.setFillColor(sf::Color(186, 230, 253, 55));
        window.draw(glow);

        // Main blue arc line (3px thick)
        sf::ConvexShape seg;
        seg.setPointCount(4);
        seg.setPoint(0, sf::Vector2f(x1, y1));
        seg.setPoint(1, sf::Vector2f(x2, y2));
        seg.setPoint(2, sf::Vector2f(x2, y2 + 3.5f));
        seg.setPoint(3, sf::Vector2f(x1, y1 + 3.5f));
        seg.setFillColor(sf::Color(2, 132, 199));
        window.draw(seg);
    }

    std::string curRoomCode = "01";
    for (const auto& st : showtimeList) {
        if (st.getMaSuatChieu() == currentShowtimeId) {
            curRoomCode = st.getMaPhong();
            break;
        }
    }
    drawCenteredTxt("MÀN HÌNH CHIẾU (SCREEN " + curRoomCode + ")", scrCenterX, screenY + 26.f, 11, sf::Color(100, 116, 139), true);

    // Draw Row Labels dynamically from currentSeats on Left and Right of Grid
    std::map<char, std::pair<float, float>> rowXBounds; // rowChar -> (minX, maxX)
    std::map<char, float> rowYPositions;
    for (const auto& s : currentSeats) {
        if (!s.maGhe.empty()) {
            char rc = s.maGhe[0];
            if (s.maGhe.rfind("SW", 0) == 0) rc = 'S';
            if (rowXBounds.find(rc) == rowXBounds.end()) {
                rowXBounds[rc] = {s.position.x, s.position.x + s.size.x};
                rowYPositions[rc] = s.position.y + s.size.y / 2.f;
            } else {
                rowXBounds[rc].first = std::min(rowXBounds[rc].first, s.position.x);
                rowXBounds[rc].second = std::max(rowXBounds[rc].second, s.position.x + s.size.x);
            }
        }
    }
    for (const auto& kv : rowXBounds) {
        char rc = kv.first;
        float yMid = rowYPositions[rc];
        std::string lbl(1, rc);
        if (rc == 'S') lbl = "SW";
        sf::Color lblCol = (rc == 'S') ? sf::Color(190, 24, 93) : ((rc >= 'D') ? sf::Color(180, 83, 9) : sf::Color(100, 116, 139));
        drawCenteredTxt(lbl, kv.second.first - 24.f, yMid, 11, lblCol, true);
        drawCenteredTxt(lbl, kv.second.second + 24.f, yMid, 11, lblCol, true);
    }

    // Clean Empty State when no showtime or no seats available (avoid giant blank white void)
    if (currentShowtimeId.empty() || currentSeats.empty()) {
        float esW = 460.f;
        float esH = 168.f;
        float esX = leftColX + (leftColW - esW) * 0.5f;
        float esY = 470.f;
        RoundedRectRenderer::render(window, sf::Vector2f(esX, esY), sf::Vector2f(esW, esH), 12.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
        RoundedRectRenderer::render(window, sf::Vector2f(esX + esW * 0.5f - 22.f, esY + 24.f), sf::Vector2f(44.f, 44.f), 22.f, sf::Color(224, 242, 254));
        RoundedRectRenderer::render(window, sf::Vector2f(esX + esW * 0.5f - 10.f, esY + 38.f), sf::Vector2f(20.f, 14.f), 3.f, sf::Color(2, 132, 199));
        drawCenteredTxt("Chưa có sơ đồ ghế để chọn", esX + esW * 0.5f, esY + 94.f, 14, sf::Color(15, 23, 42), true);
        drawCenteredTxt("Vui lòng chọn ngày và suất chiếu đang hoạt động ở thanh phía trên.", esX + esW * 0.5f, esY + 122.f, 11, sf::Color(100, 116, 139), false);
    }

    // Draw All Seats in Matrix
    for (const auto& s : currentSeats) {
        sf::Color fCol = sf::Color(226, 232, 240);
        sf::Color oCol = sf::Color(203, 213, 225);
        sf::Color tCol = sf::Color(51, 65, 85);

        if (s.trangThai == "DaDat") {
            fCol = sf::Color(241, 245, 249);
            oCol = sf::Color(226, 232, 240);
            tCol = sf::Color(148, 163, 184);
        } else if (s.isSelected) {
            fCol = sf::Color(5, 150, 105); // Emerald Green #059669
            oCol = sf::Color(4, 120, 87);
            tCol = sf::Color::White;
        } else if (s.loaiGhe == "VIP") {
            fCol = sf::Color(254, 249, 195); // Warm cream yellow #fef9c3
            oCol = sf::Color(245, 158, 11);  // Amber border #f59e0b
            tCol = sf::Color(146, 64, 14);   // Dark amber text #92400e
        } else if (s.loaiGhe == "Sweetbox" || s.loaiGhe == "Couple") {
            fCol = sf::Color(252, 231, 243); // Soft pink #fce7f3
            oCol = sf::Color(236, 72, 153);  // Pink border #ec4899
            tCol = sf::Color(190, 24, 93);   // Magenta text #be185d
        } else if (s.loaiGhe != "Standard") {
            fCol = sf::Color(240, 249, 255);
            oCol = sf::Color(14, 165, 233);
            tCol = sf::Color(3, 105, 161);
            for (const auto& st : seatTypeList) {
                if (st.tenLoai == s.loaiGhe) {
                    oCol = st.mauSac;
                    break;
                }
            }
        }

        RoundedRectRenderer::render(
            window,
            s.position,
            s.size,
            6.f,
            fCol,
            1.2f,
            oCol
        );

        std::string dispLabel = s.maGhe;
        if (s.trangThai == "DaDat") {
            dispLabel = (s.loaiGhe == "Sweetbox") ? "X ĐÃ BÁN" : "X";
        }
        drawCenteredTxt(
            dispLabel,
            s.position.x + s.size.x / 2.f,
            s.position.y + s.size.y / 2.f,
            (s.loaiGhe == "Sweetbox" ? 10 : 11),
            tCol,
            true
        );
    }

    // ==========================================
    // 3. BOTTOM LEGEND BAR (Separate Card at y = 902.f)
    // ==========================================
    float legCardX = leftColX + 24.f;
    float legCardW = leftColW - 48.f; // 900.f
    float legCardY = 902.f;
    float legCardH = 50.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(legCardX, legCardY),
        sf::Vector2f(legCardW, legCardH),
        10.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    // Get dynamic prices for legend
    double stdPrice = 75000.0, vipPrice = 90000.0, swPrice = 160000.0;
    for (const auto& s : currentSeats) {
        if (s.loaiGhe == "Standard") stdPrice = s.donGia;
        else if (s.loaiGhe == "VIP") vipPrice = s.donGia;
        else if (s.loaiGhe == "Sweetbox") swPrice = s.donGia;
    }

    float legBoxY = legCardY + 15.f;
    auto drawLegItem = [&](float lx, const std::string& label, const std::string& pricePart, const sf::Color& fCol, const sf::Color& oCol, const sf::Color& txtCol, bool showX = false) {
        RoundedRectRenderer::render(window, sf::Vector2f(lx, legBoxY), sf::Vector2f(20.f, 20.f), 4.f, fCol, 1.2f, oCol);
        if (showX) {
            drawCenteredTxt("X", lx + 10.f, legBoxY + 10.f, 10, sf::Color(148, 163, 184), true);
        }
        drawTxt(label, lx + 28.f, legBoxY + 2.f, 11, txtCol, !pricePart.empty());
    };

    std::string stdK = std::to_string(static_cast<int>(std::round(stdPrice / 1000.0))) + "k";
    std::string vipK = std::to_string(static_cast<int>(std::round(vipPrice / 1000.0))) + "k";
    std::string swK  = std::to_string(static_cast<int>(std::round(swPrice / 1000.0))) + "k";

    drawLegItem(legCardX + 36.f,  "Thường: " + stdK,    stdK, sf::Color(226, 232, 240), sf::Color(203, 213, 225), sf::Color(51, 65, 85));
    drawLegItem(legCardX + 206.f, "VIP: " + vipK,       vipK, sf::Color(254, 249, 195), sf::Color(245, 158, 11),  sf::Color(146, 64, 14));
    drawLegItem(legCardX + 356.f, "Sweetbox: " + swK,   swK,  sf::Color(252, 231, 243), sf::Color(236, 72, 153),  sf::Color(190, 24, 93));
    drawLegItem(legCardX + 546.f, "Đang chọn",          "1",  sf::Color(5, 150, 105),   sf::Color(4, 120, 87),    sf::Color(5, 150, 105));
    drawLegItem(legCardX + 696.f, "Đã bán",             "",   sf::Color(241, 245, 249), sf::Color(203, 213, 225), sf::Color(100, 116, 139), true);

    // ==========================================
    // 4. RIGHT PANEL: CART, F&B, LOYALTY, PAYMENT
    // ==========================================
    // Find current movie short title for seat description
    std::string curMovieShort = "Phim";
    for (const auto& m : movieList) {
        if (m.getMaPhim() == posSelectedMovieId) {
            curMovieShort = m.getTenPhim();
            size_t colonPos = curMovieShort.find(':');
            if (colonPos != std::string::npos) {
                curMovieShort = curMovieShort.substr(0, colonPos);
            }
            break;
        }
    }

    // ------------------------------------------
    // 4.1 CARD 1: GHẾ ĐANG CHỌN (y = 74.f, h = 166.f)
    // ------------------------------------------
    float rc1Y = 74.f;
    float rc1H = 166.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(rightStartX, rc1Y),
        sf::Vector2f(rightW, rc1H),
        10.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    // Ticket icon + title
    RoundedRectRenderer::render(window, sf::Vector2f(rightStartX + 14.f, rc1Y + 13.f), sf::Vector2f(16.f, 14.f), 3.f, sf::Color(224, 242, 254), 1.f, sf::Color(2, 132, 199));
    drawTxt("GHẾ ĐANG CHỌN (" + std::to_string(selectedSeatCodes.size()) + " VÉ)", rightStartX + 36.f, rc1Y + 12.f, 11, sf::Color(2, 132, 199), true);
    if (btnPosSeatClear) btnPosSeatClear->draw(window);

    // Helper for clipped scrolling sub-view within the current logical coordinate system
    auto makeClippedView = [&](float cx, float cy, float cw, float ch) -> sf::View {
        sf::View baseView = window.getView();
        sf::Vector2f baseCenter = baseView.getCenter();
        sf::Vector2f baseSize = baseView.getSize();
        sf::FloatRect baseVp = baseView.getViewport();
        float baseLeft = baseCenter.x - baseSize.x * 0.5f;
        float baseTop = baseCenter.y - baseSize.y * 0.5f;
        float vpLeft = baseVp.left + ((cx - baseLeft) / baseSize.x) * baseVp.width;
        float vpTop = baseVp.top + ((cy - baseTop) / baseSize.y) * baseVp.height;
        float vpW = (cw / baseSize.x) * baseVp.width;
        float vpH = (ch / baseSize.y) * baseVp.height;
        sf::View clipView(sf::FloatRect(cx, cy, cw, ch));
        clipView.setViewport(sf::FloatRect(vpLeft, vpTop, vpW, vpH));
        return clipView;
    };

    float seatClipY = rc1Y + 36.f;
    float seatClipH = 92.f;
    float seatRowH = 44.f;
    float seatContentH = static_cast<float>(selectedSeatCodes.size()) * seatRowH;
    float maxSeatScroll = std::max(0.f, seatContentH - seatClipH);
    if (posSeatScrollOffset > maxSeatScroll) posSeatScrollOffset = maxSeatScroll;
    if (posSeatScrollOffset < 0.f) posSeatScrollOffset = 0.f;

    if (!selectedSeatCodes.empty()) {
        sf::View prevView = window.getView();
        window.setView(makeClippedView(rightStartX + 10.f, seatClipY, rightW - 20.f, seatClipH));
        float itemW = (maxSeatScroll > 0.f) ? (rightW - 36.f) : (rightW - 28.f);
        for (size_t i = 0; i < selectedSeatCodes.size(); ++i) {
            float itemY = rc1Y + 38.f + static_cast<float>(i) * seatRowH - posSeatScrollOffset;
            if (itemY + 38.f < seatClipY - 4.f || itemY > seatClipY + seatClipH + 4.f) continue;

            std::string code = selectedSeatCodes[i];
            std::string sType = "VIP";
            double sPrice = 90000.0;
            for (const auto& s : currentSeats) {
                if (s.maGhe == code) {
                    sType = s.loaiGhe;
                    sPrice = s.donGia;
                    break;
                }
            }

            RoundedRectRenderer::render(
                window,
                sf::Vector2f(rightStartX + 14.f, itemY),
                sf::Vector2f(itemW, 38.f),
                6.f,
                sf::Color(248, 250, 252),
                1.f,
                sf::Color(226, 232, 240)
            );

            sf::Color bFill = sf::Color(254, 243, 199);
            sf::Color bOut  = sf::Color(245, 158, 11);
            sf::Color bTxt  = sf::Color(180, 83, 9);
            std::string typeLabelVN = "Ghế VIP";
            if (sType == "Standard") {
                bFill = sf::Color(224, 242, 254);
                bOut  = sf::Color(56, 189, 248);
                bTxt  = sf::Color(3, 105, 161);
                typeLabelVN = "Ghế Thường";
            } else if (sType == "Sweetbox" || sType == "Couple") {
                bFill = sf::Color(252, 231, 243);
                bOut  = sf::Color(244, 114, 182);
                bTxt  = sf::Color(190, 24, 93);
                typeLabelVN = "Ghế Đôi";
            }

            float badgeW = (code.size() > 3) ? 62.f : 36.f;
            RoundedRectRenderer::render(window, sf::Vector2f(rightStartX + 22.f, itemY + 7.f), sf::Vector2f(badgeW, 24.f), 4.f, bFill, 1.f, bOut);
            drawCenteredTxt(code, rightStartX + 22.f + badgeW / 2.f, itemY + 19.f, 10, bTxt, true);

            drawTxt(typeLabelVN + " (" + curMovieShort + ")", rightStartX + 28.f + badgeW, itemY + 11.f, 11, sf::Color(51, 65, 85));
            drawRightTxt(formatVND(sPrice), rightStartX + 14.f + itemW - 28.f, itemY + 11.f, 11, sf::Color(15, 23, 42), true);
            drawCenteredTxt("×", rightStartX + 14.f + itemW - 12.f, itemY + 19.f, 14, sf::Color(148, 163, 184), true);
        }
        window.setView(prevView);

        // Subtle vertical scrollbar when overflowing
        if (maxSeatScroll > 0.f) {
            float sbX = rightStartX + rightW - 14.f;
            float sbTrackH = seatClipH - 4.f;
            float sbThumbH = std::max(22.f, sbTrackH * (seatClipH / seatContentH));
            float sbThumbY = seatClipY + 2.f + (posSeatScrollOffset / maxSeatScroll) * (sbTrackH - sbThumbH);
            RoundedRectRenderer::render(window, sf::Vector2f(sbX, seatClipY + 2.f), sf::Vector2f(4.f, sbTrackH), 2.f, sf::Color(241, 245, 249));
            RoundedRectRenderer::render(window, sf::Vector2f(sbX, sbThumbY), sf::Vector2f(4.f, sbThumbH), 2.f, sf::Color(148, 163, 184));
            drawTxt("Cuộn để xem (" + std::to_string(selectedSeatCodes.size()) + " ghế)", rightStartX + 14.f, rc1Y + 136.f, 10, sf::Color(100, 116, 139));
        }
    } else {
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(rightStartX + 14.f, rc1Y + 44.f),
            sf::Vector2f(rightW - 28.f, 70.f),
            6.f,
            sf::Color(248, 250, 252),
            1.f,
            sf::Color(226, 232, 240)
        );
        drawCenteredTxt("Chưa chọn ghế nào trên sơ đồ", rightStartX + rightW / 2.f, rc1Y + 79.f, 11, sf::Color(148, 163, 184));
    }

    drawRightTxt("Tiền ghế: " + formatVND(posSeatTotal), rightStartX + rightW - 14.f, rc1Y + 136.f, 12, sf::Color(2, 132, 199), true);

    // ------------------------------------------
    // 4.2 CARD 2: F&B ĐÃ CHỌN (y = 248.f, h = 152.f)
    // ------------------------------------------
    float rc2Y = 248.f;
    float rc2H = 152.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(rightStartX, rc2Y),
        sf::Vector2f(rightW, rc2H),
        10.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    RoundedRectRenderer::render(window, sf::Vector2f(rightStartX + 14.f, rc2Y + 11.f), sf::Vector2f(16.f, 16.f), 3.f, sf::Color(254, 243, 199), 1.f, sf::Color(245, 158, 11));
    drawTxt("F&B ĐÃ CHỌN", rightStartX + 36.f, rc2Y + 11.f, 11, sf::Color(194, 65, 12), true);
    if (btnPosAddFnb) btnPosAddFnb->draw(window);

    // Aggregate F&B items by name so quantity is displayed cleanly ("1x Combo My Sweet...")
    struct AggFnb {
        std::string name;
        int qty;
        double total;
    };
    std::vector<AggFnb> groupedFnb;
    for (const auto& f : posSelectedFnb) {
        bool found = false;
        for (auto& g : groupedFnb) {
            if (g.name == f.first) {
                g.qty++;
                g.total += f.second;
                found = true;
                break;
            }
        }
        if (!found) {
            groupedFnb.push_back({f.first, 1, f.second});
        }
    }

    float fnbClipY = rc2Y + 36.f;
    float fnbClipH = 82.f;
    float fnbRowH = 42.f;
    float fnbContentH = (groupedFnb.size() == 1) ? 54.f : static_cast<float>(groupedFnb.size()) * fnbRowH;
    float maxFnbScroll = std::max(0.f, fnbContentH - fnbClipH);
    if (posFnbScrollOffset > maxFnbScroll) posFnbScrollOffset = maxFnbScroll;
    if (posFnbScrollOffset < 0.f) posFnbScrollOffset = 0.f;

    if (!groupedFnb.empty()) {
        sf::View prevView = window.getView();
        window.setView(makeClippedView(rightStartX + 10.f, fnbClipY, rightW - 20.f, fnbClipH));
        float fnbItemW = (maxFnbScroll > 0.f) ? (rightW - 36.f) : (rightW - 28.f);
        for (size_t i = 0; i < groupedFnb.size(); ++i) {
            float fy = rc2Y + 38.f + static_cast<float>(i) * fnbRowH - posFnbScrollOffset;
            float boxH = (groupedFnb.size() == 1) ? 54.f : 38.f;
            if (fy + boxH < fnbClipY - 4.f || fy > fnbClipY + fnbClipH + 4.f) continue;

            RoundedRectRenderer::render(
                window,
                sf::Vector2f(rightStartX + 14.f, fy),
                sf::Vector2f(fnbItemW, boxH),
                6.f,
                sf::Color(248, 250, 252),
                1.f,
                sf::Color(226, 232, 240)
            );
            std::string titleLine = std::to_string(groupedFnb[i].qty) + "x " + groupedFnb[i].name;
            drawTxt(titleLine, rightStartX + 22.f, fy + (boxH - 16.f) * 0.5f, 11, sf::Color(15, 23, 42), true);
            drawRightTxt(formatVND(groupedFnb[i].total), rightStartX + 14.f + fnbItemW - 28.f, fy + (boxH - 16.f) * 0.5f, 11, sf::Color(15, 23, 42), true);
            drawCenteredTxt("×", rightStartX + 14.f + fnbItemW - 12.f, fy + boxH * 0.5f, 14, sf::Color(148, 163, 184), true);
        }
        window.setView(prevView);

        if (maxFnbScroll > 0.f) {
            float sbX = rightStartX + rightW - 14.f;
            float sbTrackH = fnbClipH - 4.f;
            float sbThumbH = std::max(20.f, sbTrackH * (fnbClipH / fnbContentH));
            float sbThumbY = fnbClipY + 2.f + (posFnbScrollOffset / maxFnbScroll) * (sbTrackH - sbThumbH);
            RoundedRectRenderer::render(window, sf::Vector2f(sbX, fnbClipY + 2.f), sf::Vector2f(4.f, sbTrackH), 2.f, sf::Color(241, 245, 249));
            RoundedRectRenderer::render(window, sf::Vector2f(sbX, sbThumbY), sf::Vector2f(4.f, sbThumbH), 2.f, sf::Color(148, 163, 184));
            drawTxt("Cuộn để xem (" + std::to_string(groupedFnb.size()) + " món)", rightStartX + 14.f, rc2Y + 124.f, 10, sf::Color(100, 116, 139));
        }
    } else {
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(rightStartX + 14.f, rc2Y + 42.f),
            sf::Vector2f(rightW - 28.f, 54.f),
            6.f,
            sf::Color(248, 250, 252),
            1.f,
            sf::Color(226, 232, 240)
        );
        drawCenteredTxt("Chưa chọn bắp nước / Combo F&B", rightStartX + rightW / 2.f, rc2Y + 69.f, 11, sf::Color(148, 163, 184));
    }

    drawRightTxt("Tiền F&B: " + formatVND(posFnbTotal), rightStartX + rightW - 14.f, rc2Y + 123.f, 13, sf::Color(180, 83, 9), true);

    // ------------------------------------------
    // 4.3 CARD 3: KHÁCH HÀNG & VOUCHER (y = 408.f, h = 166.f)
    // ------------------------------------------
    float rc3Y = 408.f;
    float rc3H = 166.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(rightStartX, rc3Y),
        sf::Vector2f(rightW, rc3H),
        10.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    drawTxt("Khách hàng thành viên (SĐT / Mã thẻ)", rightStartX + 14.f, rc3Y + 10.f, 11, sf::Color(30, 41, 59), true);
    if (inputPosMemberPhone) inputPosMemberPhone->draw(window);
    if (btnPosApplyMember) btnPosApplyMember->draw(window);

    // Member info bar + "Quy đổi điểm" button (enabled only when member found & points > 0)
    float memBarW = rightW - 28.f - 114.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(rightStartX + 14.f, rc3Y + 68.f),
        sf::Vector2f(memBarW, 28.f),
        5.f,
        sf::Color(240, 249, 255),
        1.f,
        sf::Color(186, 230, 253)
    );
    std::string memDisp = posMemberName.empty() ? "Khách lẻ" : posMemberName;
    drawTxt(memDisp, rightStartX + 22.f, rc3Y + 73.f, 10, sf::Color(15, 23, 42), true);
    drawRightTxt(formatNumberDots(posMemberPoints) + " điểm", rightStartX + 14.f + memBarW - 8.f, rc3Y + 73.f, 10, sf::Color(2, 132, 199), true);

    if (btnPosOpenPointsModal) {
        bool canRedeem = (!posMemberId.empty() && posMemberPoints > 0);
        if (btnPosOpenPointsModal->isEnabled() != canRedeem) {
            btnPosOpenPointsModal->setEnabled(canRedeem);
        }
        if (canRedeem) {
            btnPosOpenPointsModal->setCustomColors(
                posRedeemedPoints > 0 ? sf::Color(220, 252, 231) : sf::Color(254, 243, 199),
                posRedeemedPoints > 0 ? sf::Color(187, 247, 208) : sf::Color(253, 230, 138),
                sf::Color(251, 191, 36),
                sf::Color(241, 245, 249)
            );
            btnPosOpenPointsModal->setTextColor(posRedeemedPoints > 0 ? sf::Color(21, 128, 61) : sf::Color(180, 83, 9));
            btnPosOpenPointsModal->setText(posRedeemedPoints > 0 ? ("Đổi " + std::to_string(posRedeemedPoints) + " đ") : "Quy đổi điểm");
        } else {
            btnPosOpenPointsModal->setCustomColors(sf::Color(241, 245, 249), sf::Color(241, 245, 249), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
            btnPosOpenPointsModal->setTextColor(sf::Color(148, 163, 184));
            btnPosOpenPointsModal->setText("Quy đổi điểm");
        }
        btnPosOpenPointsModal->draw(window);
    }

    drawTxt("Mã khuyến mãi / Voucher", rightStartX + 14.f, rc3Y + 102.f, 11, sf::Color(30, 41, 59), true);
    if (inputPosVoucher) inputPosVoucher->draw(window);
    if (btnPosOpenVoucherPicker) btnPosOpenVoucherPicker->draw(window);
    if (btnPosApplyVoucher) btnPosApplyVoucher->draw(window);

    // ------------------------------------------
    // 4.4 CARD 4: PAYMENT METHOD & CHECKOUT (Dynamic height/layout for CASH vs QR/CARD)
    // ------------------------------------------
    bool isCashMode = (posPaymentMethod == 0);
    float rc4Y = 582.f;
    float cashBlockH = isCashMode ? 76.f : 0.f; // Collapsed cleanly when QR or CARD is selected
    float ptsRowH = (posPointsDiscount > 0.0) ? 20.f : 0.f;
    float divY = 674.f + cashBlockH;
    float sumStartY = divY + 8.f;
    float grandY = sumStartY + 66.f + ptsRowH;
    float checkoutY = grandY + 34.f;
    float rc4H = (checkoutY + 56.f) - rc4Y;

    RoundedRectRenderer::render(
        window,
        sf::Vector2f(rightStartX, rc4Y),
        sf::Vector2f(rightW, rc4H),
        10.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    drawTxt("PHƯƠNG THỨC THANH TOÁN:", rightStartX + 14.f, rc4Y + 11.f, 11, sf::Color(51, 65, 85), true);
    if (posPaymentMethod < 0) {
        drawRightTxt("Chưa chọn phương thức", rightStartX + rightW - 14.f, rc4Y + 12.f, 10, sf::Color(148, 163, 184));
    }

    // 3 Payment Method Cards (Tiền mặt, Quét QR, Thẻ POS)
    float pmY = rc4Y + 32.f;
    float pmW = 134.f;
    float pmH = 48.f;
    float pmGap = 10.f;
    const char* pmNames[3] = {"Tiền mặt", "Quét QR", "Thẻ POS"};
    const char* pmIcons[3] = {"[đ]", "[QR]", "[POS]"};

    for (int p = 0; p < 3; ++p) {
        float px = rightStartX + 14.f + static_cast<float>(p) * (pmW + pmGap);
        bool isSel = (posPaymentMethod == p);
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(px, pmY),
            sf::Vector2f(pmW, pmH),
            6.f,
            isSel ? sf::Color(2, 132, 199) : sf::Color::White,
            1.f,
            isSel ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225)
        );
        drawCenteredTxt(pmIcons[p], px + pmW / 2.f, pmY + 14.f, 10, isSel ? sf::Color::White : sf::Color(2, 132, 199), true);
        drawCenteredTxt(pmNames[p], px + pmW / 2.f, pmY + 33.f, 11, isSel ? sf::Color::White : sf::Color(30, 41, 59), true);
    }

    // Cash Given & Change Returned — ONLY shown when CASH (posPaymentMethod == 0), with generous 16px gap below payment cards
    if (isCashMode) {
        float halfCashW = (rightW - 28.f - 12.f) * 0.5f;
        float changeBoxX = rightStartX + 14.f + halfCashW + 12.f;
        float cashLblY = pmY + pmH + 14.f; // 676.f (clear 14px breathing room)
        float cashBoxY = cashLblY + 22.f;  // 698.f

        drawTxt("Tiền khách đưa:", rightStartX + 14.f, cashLblY, 10, sf::Color(51, 65, 85), true);
        drawTxt("Tiền thừa trả khách:", changeBoxX, cashLblY, 10, sf::Color(51, 65, 85), true);

        if (inputPosCashGiven) {
            inputPosCashGiven->setPosition(sf::Vector2f(rightStartX + 14.f, cashBoxY));
            inputPosCashGiven->draw(window);
        }

        bool hasCashInput = (inputPosCashGiven && !inputPosCashGiven->getText().empty());
        double rawDiff = posCashGivenAmount - posGrandTotal;
        bool isShortage = (hasCashInput && posGrandTotal > 0.0 && rawDiff < 0.0);
        double displayChange = hasCashInput ? std::max(0.0, rawDiff) : 0.0;

        RoundedRectRenderer::render(
            window,
            sf::Vector2f(changeBoxX, cashBoxY),
            sf::Vector2f(halfCashW, 34.f),
            6.f,
            isShortage ? sf::Color(254, 242, 242) : sf::Color(236, 253, 245),
            1.f,
            isShortage ? sf::Color(252, 165, 165) : sf::Color(167, 243, 208)
        );
        drawRightTxt(formatVND(displayChange), changeBoxX + halfCashW - 10.f, cashBoxY + 8.f, 12,
                     isShortage ? sf::Color(185, 28, 28) : sf::Color(4, 120, 87), true);

        if (isShortage) {
            drawTxt("Thiếu: " + formatVND(-rawDiff), changeBoxX, cashBoxY + 36.f, 10, sf::Color(220, 38, 38), true);
        }
    }

    // Divider line
    sf::RectangleShape sumDiv(sf::Vector2f(rightW - 28.f, 1.f));
    sumDiv.setPosition(rightStartX + 14.f, divY);
    sumDiv.setFillColor(sf::Color(226, 232, 240));
    window.draw(sumDiv);

    // Breakdown Rows
    float curRowY = sumStartY;
    drawTxt("Tiền vé ghế (" + std::to_string(selectedSeatCodes.size()) + " vé):", rightStartX + 14.f, curRowY, 11, sf::Color(51, 65, 85));
    drawRightTxt(formatVND(posSeatTotal), rightStartX + rightW - 14.f, curRowY, 11, sf::Color(15, 23, 42), true);
    curRowY += 20.f;

    drawTxt("Tiền F&B bắp nước:", rightStartX + 14.f, curRowY, 11, sf::Color(51, 65, 85));
    drawRightTxt(formatVND(posFnbTotal), rightStartX + rightW - 14.f, curRowY, 11, sf::Color(15, 23, 42), true);
    curRowY += 20.f;

    if (posPointsDiscount > 0.0) {
        drawTxt("Quy đổi điểm (" + std::to_string(posRedeemedPoints) + " điểm):", rightStartX + 14.f, curRowY, 11, sf::Color(180, 83, 9), true);
        drawRightTxt("-" + formatVND(posPointsDiscount), rightStartX + rightW - 14.f, curRowY, 11, sf::Color(180, 83, 9), true);
        curRowY += 20.f;
    }

    std::string vLabel = "Ưu đãi Voucher (" + (posVoucherApplied && !posVoucherCode.empty() ? posVoucherCode : "Không") + "):";
    drawTxt(vLabel, rightStartX + 14.f, curRowY, 11, sf::Color(4, 120, 87), true);
    drawRightTxt("-" + formatVND(posDiscountAmount), rightStartX + rightW - 14.f, curRowY, 11, sf::Color(4, 120, 87), true);

    // Grand Total Row
    drawTxt("TỔNG CỘNG:", rightStartX + 14.f, grandY + 4.f, 13, sf::Color(15, 23, 42), true);
    drawRightTxt(formatVND(posGrandTotal), rightStartX + rightW - 14.f, grandY - 2.f, 18, sf::Color(5, 150, 105), true);

    // Sync Checkout (prominent, wider) & Cancel (compact) side-by-side on the action row
    float actTotalW = rightW - 28.f;
    float cancelW = 118.f;
    float actGap = 12.f;
    float checkoutW = actTotalW - cancelW - actGap;
    if (btnPosCheckout) {
        btnPosCheckout->setPosition(sf::Vector2f(rightStartX + 14.f, checkoutY));
        btnPosCheckout->setSize(sf::Vector2f(checkoutW, 44.f));
        btnPosCheckout->draw(window);
    }
    if (btnPosCancel) {
        btnPosCancel->setPosition(sf::Vector2f(rightStartX + 14.f + checkoutW + actGap, checkoutY));
        btnPosCancel->setSize(sf::Vector2f(cancelW, 44.f));
        btnPosCancel->draw(window);
    }

    // -------------------------------------------------------------
    // Promotion Picker Modal (Synced with F&B Picker & Admin Style)
    // -------------------------------------------------------------
    if (posPromoDropdownOpen) {
        sf::RectangleShape backdrop(sf::Vector2f(1728.f, 972.f));
        backdrop.setFillColor(sf::Color(15, 23, 42, 135));
        window.draw(backdrop);

        float popX = 544.f;
        float popY = 236.f;
        float popW = 640.f;
        float popH = 500.f;

        RoundedRectRenderer::render(
            window,
            sf::Vector2f(popX, popY),
            sf::Vector2f(popW, popH),
            14.f,
            sf::Color::White,
            1.f,
            sf::Color(203, 213, 225)
        );

        // Header
        drawTxt("CHỌN MÃ KHUYẾN MÃI / VOUCHER", popX + 24.f, popY + 18.f, 14, sf::Color(15, 23, 42), true);
        RoundedRectRenderer::render(window, sf::Vector2f(popX + popW - 50.f, popY + 14.f), sf::Vector2f(30.f, 30.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
        drawCenteredTxt("×", popX + popW - 35.f, popY + 29.f, 15, sf::Color(71, 85, 105), true);

        sf::RectangleShape pDiv(sf::Vector2f(popW - 48.f, 1.f));
        pDiv.setPosition(popX + 24.f, popY + 56.f);
        pDiv.setFillColor(sf::Color(226, 232, 240));
        window.draw(pDiv);

        // Filter promotions from SQLite — ONLY active, valid by local date (startDate <= today <= endDate), and matching current movie
        int todayKey = DateFormat::dateKey(getRealTimeTodayStr());
        std::string errUnused;

        struct PromoItemDisplay {
            std::string maCode;
            std::string tenKM;
            int phanTram;
            int mucGiam;
            std::string hanDung;
            std::string phamVi;
        };
        std::vector<PromoItemDisplay> matchingPromos;

        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK) {
            std::string q = "SELECT maCode, tenKhuyenMai, phanTramGiam, mucGiamToiDa, ngayBatDau, ngayKetThuc, phamViApDung FROM promotions;";
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(dbConn, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char* cCode = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                    const char* cTen = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                    int pt = sqlite3_column_int(stmt, 2);
                    int mg = sqlite3_column_int(stmt, 3);
                    const char* cStart = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
                    const char* cHan = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
                    const char* cPv = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));

                    std::string codeStr = cCode ? cCode : "";
                    std::string tenStr = cTen ? cTen : "";
                    std::string startStr = cStart ? cStart : "";
                    std::string hanStr = cHan ? cHan : "";
                    std::string pvStr = cPv ? cPv : "All";

                    if (!validatePosPromoEligibility(startStr, hanStr, pvStr, posSelectedMovieId, todayKey, errUnused)) {
                        continue;
                    }
                    matchingPromos.push_back({codeStr, tenStr, pt, mg, hanStr, pvStr});
                }
                sqlite3_finalize(stmt);
            }
            sqlite3_close(dbConn);
        }

        float listY = popY + 68.f;
        float itemH = 60.f;
        int maxItems = 6;

        if (matchingPromos.empty()) {
            RoundedRectRenderer::render(window, sf::Vector2f(popX + 24.f, listY), sf::Vector2f(popW - 48.f, 110.f), 10.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
            drawCenteredTxt("Không tìm thấy mã khuyến mãi phù hợp.", popX + popW * 0.5f, listY + 55.f, 12, sf::Color(100, 116, 139));
        } else {
            int totalMatching = static_cast<int>(matchingPromos.size());
            if (posPromoScrollOffset > std::max(0, totalMatching - maxItems)) {
                posPromoScrollOffset = std::max(0, totalMatching - maxItems);
            }
            if (posPromoScrollOffset < 0) posPromoScrollOffset = 0;

            sf::Vector2f mPos = window.mapPixelToCoords(sf::Mouse::getPosition(window));
            for (int i = 0; i < maxItems && (posPromoScrollOffset + i) < totalMatching; ++i) {
                const auto& item = matchingPromos[posPromoScrollOffset + i];
                float iy = listY + static_cast<float>(i) * itemH;
                float cardH = itemH - 8.f;
                float cardMidY = iy + cardH * 0.5f;
                bool isHover = (mPos.x >= popX + 24.f && mPos.x <= popX + popW - 24.f && mPos.y >= iy && mPos.y <= iy + cardH);
                bool isCurApplied = (posVoucherApplied && posVoucherCode == item.maCode);

                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(popX + 24.f, iy),
                    sf::Vector2f(popW - 48.f, cardH),
                    10.f,
                    isCurApplied ? sf::Color(240, 253, 244) : (isHover ? sf::Color(240, 249, 255) : sf::Color::White),
                    1.f,
                    isCurApplied ? sf::Color(134, 239, 172) : (isHover ? sf::Color(125, 211, 252) : sf::Color(226, 232, 240))
                );

                // Code badge (vertically centered)
                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(popX + 36.f, cardMidY - 13.f),
                    sf::Vector2f(124.f, 26.f),
                    6.f,
                    sf::Color(254, 243, 199),
                    1.f,
                    sf::Color(251, 191, 36)
                );
                drawCenteredTxt(item.maCode, popX + 98.f, cardMidY, 10, sf::Color(180, 83, 9), true);

                // Promo Name + Discount (clean single line, no small "Áp dụng: ..." subtitle)
                std::string discountTag = "-" + std::to_string(item.phanTram) + "%";
                if (item.mucGiam > 0) discountTag += " (Tối đa " + formatNumberDots(item.mucGiam) + " đ)";
                drawTxt(item.tenKM + "  •  " + discountTag, popX + 172.f, cardMidY - 9.f, 12, sf::Color(15, 23, 42), true);

                // Right Select Button (vertically centered)
                float selBtnX = popX + popW - 114.f;
                float selBtnY = cardMidY - 16.f;
                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(selBtnX, selBtnY),
                    sf::Vector2f(78.f, 32.f),
                    7.f,
                    isCurApplied ? sf::Color(5, 150, 105) : sf::Color(2, 132, 199)
                );
                drawCenteredTxt(isCurApplied ? "Đã chọn" : "Chọn", selBtnX + 39.f, cardMidY, 10, sf::Color::White, true);
            }

            if (totalMatching > maxItems) {
                float trackH = maxItems * itemH - 8.f;
                float barH = std::max(28.f, (static_cast<float>(maxItems) / totalMatching) * trackH);
                float barY = listY + (static_cast<float>(posPromoScrollOffset) / (totalMatching - maxItems)) * (trackH - barH);
                RoundedRectRenderer::render(window, sf::Vector2f(popX + popW - 16.f, barY), sf::Vector2f(5.f, barH), 2.5f, sf::Color(148, 163, 184));
            }
        }

        // Modal Footer
        sf::RectangleShape pfDiv(sf::Vector2f(popW - 48.f, 1.f));
        pfDiv.setPosition(popX + 24.f, popY + popH - 64.f);
        pfDiv.setFillColor(sf::Color(226, 232, 240));
        window.draw(pfDiv);

        drawTxt("Chọn một mã ưu đãi để tự động áp dụng vào hóa đơn", popX + 24.f, popY + popH - 40.f, 11, sf::Color(100, 116, 139));
        RoundedRectRenderer::render(window, sf::Vector2f(popX + popW - 114.f, popY + popH - 48.f), sf::Vector2f(90.f, 34.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt("Đóng", popX + popW - 69.f, popY + popH - 31.f, 11, sf::Color(51, 65, 85), true);
    }

    // -------------------------------------------------------------
    // F&B Picker Modal (Searchable, Category-Filtered, Scrollable)
    // -------------------------------------------------------------
    if (posFnbModalOpen) {
        sf::RectangleShape backdrop(sf::Vector2f(1728.f, 972.f));
        backdrop.setFillColor(sf::Color(15, 23, 42, 135));
        window.draw(backdrop);

        float modX = 524.f;
        float modY = 206.f;
        float modW = 680.f;
        float modH = 560.f;

        RoundedRectRenderer::render(window, sf::Vector2f(modX, modY), sf::Vector2f(modW, modH), 14.f, sf::Color::White, 1.f, sf::Color(203, 213, 225));

        // Modal Header
        drawTxt("CHỌN BẮP NƯỚC & COMBO F&B", modX + 24.f, modY + 18.f, 15, sf::Color(15, 23, 42), true);
        // Close [×] button
        RoundedRectRenderer::render(window, sf::Vector2f(modX + modW - 50.f, modY + 14.f), sf::Vector2f(30.f, 30.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
        drawCenteredTxt("×", modX + modW - 35.f, modY + 29.f, 16, sf::Color(71, 85, 105), true);

        // Search Input
        if (inputPosFnbSearch) {
            inputPosFnbSearch->draw(window);
            sf::CircleShape mLens(4.5f);
            mLens.setFillColor(sf::Color::Transparent);
            mLens.setOutlineThickness(1.5f);
            mLens.setOutlineColor(sf::Color(148, 163, 184));
            mLens.setPosition(modX + 36.f, modY + 71.f);
            window.draw(mLens);
            sf::RectangleShape mHdl(sf::Vector2f(4.5f, 1.5f));
            mHdl.setFillColor(sf::Color(148, 163, 184));
            mHdl.setPosition(modX + 44.f, modY + 79.f);
            mHdl.setRotation(45.f);
            window.draw(mHdl);
        }

        // Category Filter Pills (Tất cả / Combo / Bắp / Nước)
        const char* catNames[4] = {"Tất cả", "Combo", "Bắp", "Nước"};
        float catX = modX + 24.f;
        float catY = modY + 108.f;
        float catW[4] = {84.f, 88.f, 76.f, 80.f};
        for (int c = 0; c < 4; ++c) {
            bool act = (posFnbModalCategory == c);
            RoundedRectRenderer::render(
                window,
                sf::Vector2f(catX, catY),
                sf::Vector2f(catW[c], 30.f),
                15.f,
                act ? sf::Color(2, 132, 199) : sf::Color(248, 250, 252),
                1.f,
                act ? sf::Color(2, 132, 199) : sf::Color(226, 232, 240)
            );
            drawCenteredTxt(catNames[c], catX + catW[c] * 0.5f, catY + 15.f, 11, act ? sf::Color::White : sf::Color(51, 65, 85), true);
            catX += catW[c] + 10.f;
        }

        // Build filtered F&B items (strictly exclude discontinued items + diacritic-insensitive search + category filter)
        std::string rawQ = inputPosFnbSearch ? inputPosFnbSearch->getText() : "";
        std::string qNorm = removeVietnameseDiacritics(rawQ);
        std::vector<const FoodAndBeverage*> filteredFnb;
        for (const auto& item : fnbList) {
            if (!isPosFnbAvailable(item)) continue;
            std::string loaiNorm = removeVietnameseDiacritics(item.getLoai());
            if (posFnbModalCategory == 1 && loaiNorm.find("combo") == std::string::npos) continue;
            if (posFnbModalCategory == 2 && loaiNorm.find("bap") == std::string::npos) continue;
            if (posFnbModalCategory == 3 && loaiNorm.find("nuoc") == std::string::npos) continue;
            if (!qNorm.empty()) {
                std::string hay = removeVietnameseDiacritics(item.getTenMatHang() + " " + item.getMaMatHang() + " " + item.getLoai());
                if (hay.find(qNorm) == std::string::npos) continue;
            }
            filteredFnb.push_back(&item);
        }

        // Scrollable list area (y = modY + 150 .. modY + 495, 5 visible rows x 66px)
        float listY = modY + 150.f;
        float rowH = 66.f;
        int maxVis = 5;
        int totalFnb = static_cast<int>(filteredFnb.size());
        if (posFnbModalScrollOffset > std::max(0, totalFnb - maxVis)) {
            posFnbModalScrollOffset = std::max(0, totalFnb - maxVis);
        }
        if (posFnbModalScrollOffset < 0) posFnbModalScrollOffset = 0;

        if (filteredFnb.empty()) {
            RoundedRectRenderer::render(window, sf::Vector2f(modX + 24.f, listY), sf::Vector2f(modW - 48.f, 120.f), 10.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
            drawCenteredTxt("Không tìm thấy món F&B phù hợp với từ khóa hoặc nhóm đã chọn.", modX + modW * 0.5f, listY + 60.f, 12, sf::Color(100, 116, 139));
        } else {
            sf::Vector2f mPos = window.mapPixelToCoords(sf::Mouse::getPosition(window));
            for (int i = 0; i < maxVis && (posFnbModalScrollOffset + i) < totalFnb; ++i) {
                const FoodAndBeverage* it = filteredFnb[posFnbModalScrollOffset + i];
                float ry = listY + static_cast<float>(i) * rowH;
                bool isHov = (mPos.x >= modX + 24.f && mPos.x <= modX + modW - 24.f && mPos.y >= ry && mPos.y <= ry + rowH - 6.f);

                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(modX + 24.f, ry),
                    sf::Vector2f(modW - 48.f, rowH - 6.f),
                    10.f,
                    isHov ? sf::Color(248, 250, 252) : sf::Color::White,
                    1.f,
                    isHov ? sf::Color(186, 230, 253) : sf::Color(226, 232, 240)
                );

                // Real F&B Image from Admin fnbImageTextures (clean photo placeholder fallback if missing)
                std::string loaiLow = removeVietnameseDiacritics(it->getLoai());
                std::string unitStr = "Phần";
                std::string catBadge = "Bắp";
                if (loaiLow.find("combo") != std::string::npos) {
                    unitStr = "Combo";
                    catBadge = "Combo";
                } else if (loaiLow.find("nuoc") != std::string::npos) {
                    unitStr = "Ly / Lon";
                    catBadge = "Nước";
                }

                float tx = modX + 34.f;
                float ty = ry + 6.f;
                float tbSz = 48.f;
                RoundedRectRenderer::render(window, sf::Vector2f(tx, ty), sf::Vector2f(tbSz, tbSz), 8.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));

                auto texIt = fnbImageTextures.find(it->getMaMatHang());
                if (texIt != fnbImageTextures.end() && texIt->second && texIt->second->getSize().x > 0 && texIt->second->getSize().y > 0) {
                    sf::Sprite sp(*texIt->second);
                    float pad = 2.f;
                    float sx = (tbSz - pad * 2.f) / static_cast<float>(texIt->second->getSize().x);
                    float sy = (tbSz - pad * 2.f) / static_cast<float>(texIt->second->getSize().y);
                    sp.setScale(sx, sy);
                    sp.setPosition(tx + pad, ty + pad);
                    window.draw(sp);
                } else {
                    // Clean photo placeholder fallback matching Admin F&B
                    RoundedRectRenderer::render(window, sf::Vector2f(tx + 10.f, ty + 13.f), sf::Vector2f(28.f, 22.f), 4.f, sf::Color::White, 1.5f, sf::Color(148, 163, 184));
                    sf::CircleShape sunDot(2.5f);
                    sunDot.setFillColor(sf::Color(148, 163, 184));
                    sunDot.setPosition(tx + 15.f, ty + 17.f);
                    window.draw(sunDot);
                    sf::ConvexShape mtn(3);
                    mtn.setPoint(0, sf::Vector2f(tx + 13.f, ty + 32.f));
                    mtn.setPoint(1, sf::Vector2f(tx + 24.f, ty + 22.f));
                    mtn.setPoint(2, sf::Vector2f(tx + 35.f, ty + 32.f));
                    mtn.setFillColor(sf::Color(203, 213, 225));
                    window.draw(mtn);
                }

                // Clean single-row Item Name (larger readable font, vertically centered, no small secondary metadata)
                float rowMidY = ry + (rowH - 6.f) * 0.5f;
                drawTxt(it->getTenMatHang(), tx + 60.f, rowMidY - 10.f, 14, sf::Color(15, 23, 42), true);

                // Count currently in cart
                int inCartQty = 0;
                for (const auto& f : posSelectedFnb) {
                    if (f.first == it->getTenMatHang()) inCartQty++;
                }

                // Price + Quantity Stepper (- | qty | +)
                float qtyBoxX = modX + modW - 134.f;
                float qtyBoxY = rowMidY - 16.f;
                drawRightTxt(formatVND(it->getGiaTien()), qtyBoxX - 16.f, rowMidY - 9.f, 13, sf::Color(180, 83, 9), true);

                // Minus button (-)
                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(qtyBoxX, qtyBoxY),
                    sf::Vector2f(32.f, 32.f),
                    7.f,
                    inCartQty > 0 ? sf::Color(241, 245, 249) : sf::Color(248, 250, 252),
                    1.f,
                    sf::Color(203, 213, 225)
                );
                drawCenteredTxt("-", qtyBoxX + 16.f, rowMidY, 14, inCartQty > 0 ? sf::Color(15, 23, 42) : sf::Color(148, 163, 184), true);

                // Quantity display
                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(qtyBoxX + 36.f, qtyBoxY),
                    sf::Vector2f(34.f, 32.f),
                    6.f,
                    inCartQty > 0 ? sf::Color(240, 249, 255) : sf::Color::White,
                    1.f,
                    inCartQty > 0 ? sf::Color(125, 211, 252) : sf::Color(226, 232, 240)
                );
                drawCenteredTxt(std::to_string(inCartQty), qtyBoxX + 53.f, rowMidY, 13, inCartQty > 0 ? sf::Color(2, 132, 199) : sf::Color(100, 116, 139), true);

                // Plus button (+)
                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(qtyBoxX + 74.f, qtyBoxY),
                    sf::Vector2f(32.f, 32.f),
                    7.f,
                    sf::Color(2, 132, 199)
                );
                drawCenteredTxt("+", qtyBoxX + 90.f, rowMidY, 14, sf::Color::White, true);
            }

            if (totalFnb > maxVis) {
                float trackH = maxVis * rowH - 6.f;
                float barH = std::max(28.f, (static_cast<float>(maxVis) / totalFnb) * trackH);
                float barY = listY + (static_cast<float>(posFnbModalScrollOffset) / (totalFnb - maxVis)) * (trackH - barH);
                RoundedRectRenderer::render(window, sf::Vector2f(modX + modW - 16.f, barY), sf::Vector2f(5.f, barH), 2.5f, sf::Color(148, 163, 184));
            }
        }

        // Modal Footer
        sf::RectangleShape mfDiv(sf::Vector2f(modW - 48.f, 1.f));
        mfDiv.setPosition(modX + 24.f, modY + modH - 66.f);
        mfDiv.setFillColor(sf::Color(226, 232, 240));
        window.draw(mfDiv);

        drawTxt("Đã chọn: " + std::to_string(posSelectedFnb.size()) + " món  •  Tổng F&B: " + formatVND(posFnbTotal), modX + 24.f, modY + modH - 42.f, 12, sf::Color(15, 23, 42), true);

        float doneX = modX + modW - 134.f;
        float doneY = modY + modH - 50.f;
        RoundedRectRenderer::render(window, sf::Vector2f(doneX, doneY), sf::Vector2f(110.f, 36.f), 8.f, sf::Color(5, 150, 105));
        drawCenteredTxt("Xong / Đóng", doneX + 55.f, doneY + 18.f, 12, sf::Color::White, true);
    }

    // -------------------------------------------------------------
    // Points Redemption Modal (1 điểm = 100 VNĐ, synced with Ticket.cpp)
    // -------------------------------------------------------------
    if (posPointsModalOpen) {
        sf::RectangleShape backdrop(sf::Vector2f(1728.f, 972.f));
        backdrop.setFillColor(sf::Color(15, 23, 42, 135));
        window.draw(backdrop);

        float pmX = 604.f;
        float pmY = 306.f;
        float pmW = 520.f;
        float pmH = 340.f;

        RoundedRectRenderer::render(window, sf::Vector2f(pmX, pmY), sf::Vector2f(pmW, pmH), 14.f, sf::Color::White, 1.f, sf::Color(203, 213, 225));
        drawTxt("QUY ĐỔI ĐIỂM HỘI VIÊN", pmX + 24.f, pmY + 18.f, 14, sf::Color(15, 23, 42), true);
        RoundedRectRenderer::render(window, sf::Vector2f(pmX + pmW - 50.f, pmY + 14.f), sf::Vector2f(30.f, 30.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
        drawCenteredTxt("×", pmX + pmW - 35.f, pmY + 29.f, 15, sf::Color(71, 85, 105), true);

        sf::RectangleShape pLine(sf::Vector2f(pmW - 48.f, 1.f));
        pLine.setPosition(pmX + 24.f, pmY + 56.f);
        pLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(pLine);

        double subTotal = posSeatTotal + posFnbTotal;
        int maxPtsByOrder = static_cast<int>(subTotal / 100.0);
        int maxRedeemable = std::min(posMemberPoints, maxPtsByOrder);

        RoundedRectRenderer::render(window, sf::Vector2f(pmX + 24.f, pmY + 68.f), sf::Vector2f(pmW - 48.f, 62.f), 8.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
        drawTxt("Hội viên: " + (posMemberName.empty() ? posMemberId : posMemberName), pmX + 36.f, pmY + 76.f, 11, sf::Color(15, 23, 42), true);
        drawRightTxt("Điểm khả dụng: " + formatNumberDots(posMemberPoints) + " điểm", pmX + pmW - 36.f, pmY + 76.f, 11, sf::Color(2, 132, 199), true);
        drawTxt("Tỷ lệ quy đổi: 1 điểm = 100 VNĐ  •  Tối đa cho đơn này: " + formatNumberDots(maxRedeemable) + " điểm", pmX + 36.f, pmY + 102.f, 10, sf::Color(71, 85, 105));

        drawTxt("Số điểm muốn quy đổi:", pmX + 24.f, pmY + 142.f, 11, sf::Color(51, 65, 85), true);
        if (inputPosRedeemPoints) {
            inputPosRedeemPoints->setPosition(sf::Vector2f(pmX + 24.f, pmY + 166.f));
            inputPosRedeemPoints->draw(window);
        }

        // Quick "Dùng tối đa" button
        float maxBtnX = pmX + pmW - 144.f;
        float maxBtnY = pmY + 166.f;
        RoundedRectRenderer::render(window, sf::Vector2f(maxBtnX, maxBtnY), sf::Vector2f(120.f, 38.f), 8.f, sf::Color(254, 243, 199), 1.f, sf::Color(251, 191, 36));
        drawCenteredTxt("Dùng tối đa", maxBtnX + 60.f, maxBtnY + 19.f, 11, sf::Color(180, 83, 9), true);

        int typedPts = inputPosRedeemPoints ? static_cast<int>(parseDigitsToDouble(inputPosRedeemPoints->getText())) : 0;
        int clampedPts = std::max(0, std::min(typedPts, maxRedeemable));
        double estDisc = static_cast<double>(clampedPts) * 100.0;
        bool overLimit = (typedPts > maxRedeemable);

        if (overLimit) {
            drawTxt("Vượt quá mức tối đa (" + std::to_string(maxRedeemable) + " điểm)!", pmX + 24.f, pmY + 216.f, 11, sf::Color(220, 38, 38), true);
        } else {
            drawTxt("Số tiền giảm dự kiến: -" + formatVND(estDisc), pmX + 24.f, pmY + 216.f, 12, sf::Color(5, 150, 105), true);
        }

        sf::RectangleShape pfLine(sf::Vector2f(pmW - 48.f, 1.f));
        pfLine.setPosition(pmX + 24.f, pmY + pmH - 68.f);
        pfLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(pfLine);

        // Cancel & Confirm Buttons
        float cancelBtnX = pmX + pmW - 252.f;
        float okBtnX = pmX + pmW - 144.f;
        float footBtnY = pmY + pmH - 52.f;
        RoundedRectRenderer::render(window, sf::Vector2f(cancelBtnX, footBtnY), sf::Vector2f(96.f, 36.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt("Hủy", cancelBtnX + 48.f, footBtnY + 18.f, 11, sf::Color(51, 65, 85), true);

        RoundedRectRenderer::render(window, sf::Vector2f(okBtnX, footBtnY), sf::Vector2f(120.f, 36.f), 8.f, sf::Color(5, 150, 105));
        drawCenteredTxt("Xác nhận", okBtnX + 60.f, footBtnY + 18.f, 11, sf::Color::White, true);
    }

    // -------------------------------------------------------------
    // Quick Register Member Modal (from POS "KHÔNG TÌM THẤY" popup)
    // -------------------------------------------------------------
    if (posQuickRegModalOpen) {
        sf::RectangleShape backdrop(sf::Vector2f(1728.f, 972.f));
        backdrop.setFillColor(sf::Color(15, 23, 42, 145));
        window.draw(backdrop);

        float qmW = 540.f;
        float qmH = 460.f;
        float qmX = (1728.f - qmW) * 0.5f;
        float qmY = (972.f - qmH) * 0.5f;

        RoundedRectRenderer::render(window, sf::Vector2f(qmX, qmY), sf::Vector2f(qmW, qmH), 14.f, sf::Color::White, 1.f, sf::Color(203, 213, 225));
        drawTxt("ĐĂNG KÝ NHANH HỘI VIÊN", qmX + 24.f, qmY + 18.f, 14, sf::Color(15, 23, 42), true);
        RoundedRectRenderer::render(window, sf::Vector2f(qmX + qmW - 50.f, qmY + 14.f), sf::Vector2f(30.f, 30.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
        drawCenteredTxt("×", qmX + qmW - 35.f, qmY + 29.f, 15, sf::Color(71, 85, 105), true);

        sf::RectangleShape hLine(sf::Vector2f(qmW - 48.f, 1.f));
        hLine.setPosition(qmX + 24.f, qmY + 56.f);
        hLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(hLine);

        // Field 1: Số điện thoại (bắt buộc)
        drawTxt("Số điện thoại *", qmX + 24.f, qmY + 68.f, 11, sf::Color(30, 41, 59), true);
        if (inputPosQuickRegPhone) {
            inputPosQuickRegPhone->setPosition(sf::Vector2f(qmX + 24.f, qmY + 92.f));
            inputPosQuickRegPhone->draw(window);
        }

        // Field 2: Họ và tên (bắt buộc)
        drawTxt("Họ và tên *", qmX + 24.f, qmY + 144.f, 11, sf::Color(30, 41, 59), true);
        if (inputPosQuickRegName) {
            inputPosQuickRegName->setPosition(sf::Vector2f(qmX + 24.f, qmY + 168.f));
            inputPosQuickRegName->draw(window);
        }

        // Field 3: Email (không bắt buộc)
        drawTxt("Email (tùy chọn)", qmX + 24.f, qmY + 220.f, 11, sf::Color(30, 41, 59), true);
        if (inputPosQuickRegEmail) {
            inputPosQuickRegEmail->setPosition(sf::Vector2f(qmX + 24.f, qmY + 244.f));
            inputPosQuickRegEmail->draw(window);
        }

        // Default Tier & Points Info Strip (0 điểm, Hạng Thường)
        RoundedRectRenderer::render(window, sf::Vector2f(qmX + 24.f, qmY + 300.f), sf::Vector2f(qmW - 48.f, 40.f), 8.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
        drawTxt("Hạng thẻ: Hạng Thường", qmX + 38.f, qmY + 311.f, 11, sf::Color(2, 132, 199), true);
        drawRightTxt("Điểm khởi tạo: 0 điểm", qmX + qmW - 38.f, qmY + 311.f, 11, sf::Color(5, 150, 105), true);

        // Validation / Save Error Banner
        if (!posQuickRegError.empty()) {
            drawTxt(posQuickRegError, qmX + 24.f, qmY + 352.f, 10, sf::Color(220, 38, 38), true);
        }

        sf::RectangleShape fLine(sf::Vector2f(qmW - 48.f, 1.f));
        fLine.setPosition(qmX + 24.f, qmY + qmH - 68.f);
        fLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(fLine);

        float cancelBtnX = qmX + qmW - 304.f;
        float saveBtnX = qmX + qmW - 188.f;
        float footBtnY = qmY + qmH - 52.f;

        RoundedRectRenderer::render(window, sf::Vector2f(cancelBtnX, footBtnY), sf::Vector2f(104.f, 38.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt("Hủy / Đóng", cancelBtnX + 52.f, footBtnY + 19.f, 11, sf::Color(51, 65, 85), true);

        RoundedRectRenderer::render(window, sf::Vector2f(saveBtnX, footBtnY), sf::Vector2f(164.f, 38.f), 8.f, sf::Color(5, 150, 105));
        drawCenteredTxt("Lưu & Chọn khách", saveBtnX + 82.f, footBtnY + 19.f, 11, sf::Color::White, true);
    }
}

void CinemaUIApp::openPosQuickRegModal(const std::string& prefillPhone) {
    posQuickRegError.clear();
    posFnbModalOpen = false;
    posPromoDropdownOpen = false;
    posPointsModalOpen = false;
    posQuickRegModalOpen = true;

    std::string cleaned;
    for (char ch : prefillPhone) {
        if (ch >= '0' && ch <= '9') cleaned.push_back(ch);
    }
    if (inputPosQuickRegPhone) {
        inputPosQuickRegPhone->setText(cleaned.empty() ? prefillPhone : cleaned);
        inputPosQuickRegPhone->setFocused(false);
    }
    if (inputPosQuickRegName) {
        inputPosQuickRegName->setText("");
        inputPosQuickRegName->setFocused(true);
    }
    if (inputPosQuickRegEmail) {
        inputPosQuickRegEmail->setText("");
        inputPosQuickRegEmail->setFocused(false);
    }
}

bool CinemaUIApp::submitPosQuickRegister() {
    auto trimStr = [](std::string s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return std::string();
        return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
    };

    std::string rawPhone = inputPosQuickRegPhone ? inputPosQuickRegPhone->getText() : "";
    std::string name = inputPosQuickRegName ? trimStr(inputPosQuickRegName->getText()) : "";
    std::string email = inputPosQuickRegEmail ? trimStr(inputPosQuickRegEmail->getText()) : "";

    std::string phone;
    for (char ch : rawPhone) {
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n' && ch != '-') {
            phone.push_back(ch);
        }
    }

    if (phone.empty()) {
        posQuickRegError = "Vui lòng nhập số điện thoại.";
        return false;
    }
    bool digitsOnly = std::all_of(phone.begin(), phone.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
    if (!digitsOnly || phone.size() < 9 || phone.size() > 11 || phone[0] != '0') {
        posQuickRegError = "Số điện thoại không hợp lệ (cần 9–11 chữ số, bắt đầu bằng 0).";
        return false;
    }
    if (name.empty()) {
        posQuickRegError = "Vui lòng nhập họ và tên khách hàng.";
        return false;
    }
    if (!email.empty() && (email.find('@') == std::string::npos || email.find('.') == std::string::npos)) {
        posQuickRegError = "Định dạng email không hợp lệ.";
        return false;
    }

    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) != SQLITE_OK || !dbConn) {
        if (dbConn) sqlite3_close(dbConn);
        posQuickRegError = "Không thể kết nối cơ sở dữ liệu. Vui lòng thử lại.";
        return false;
    }

    // Check duplicate phone number (parameterized)
    bool phoneExists = false;
    std::string existingOwner;
    {
        sqlite3_stmt* pStmt = nullptr;
        const char* qPhone = "SELECT maNguoiDung, hoTen FROM users WHERE REPLACE(REPLACE(TRIM(soDienThoai), ' ', ''), '-', '') = ? LIMIT 1;";
        if (sqlite3_prepare_v2(dbConn, qPhone, -1, &pStmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(pStmt, 1, phone.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(pStmt) == SQLITE_ROW) {
                phoneExists = true;
                const char* oId = reinterpret_cast<const char*>(sqlite3_column_text(pStmt, 0));
                const char* oName = reinterpret_cast<const char*>(sqlite3_column_text(pStmt, 1));
                existingOwner = (oName ? std::string(oName) : "") + " (" + (oId ? std::string(oId) : "") + ")";
            }
            sqlite3_finalize(pStmt);
        }
    }

    if (phoneExists) {
        sqlite3_close(dbConn);
        posQuickRegError = "SĐT đã đăng ký cho " + existingOwner + ". Hãy đóng form để tra cứu.";
        return false;
    }

    // Generate next unique padded U-ID (U006, U007, ...)
    int maxU = 0;
    {
        sqlite3_stmt* mStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, "SELECT maNguoiDung FROM users WHERE maNguoiDung LIKE 'U%';", -1, &mStmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(mStmt) == SQLITE_ROW) {
                const char* cId = reinterpret_cast<const char*>(sqlite3_column_text(mStmt, 0));
                if (cId && cId[0] == 'U' && cId[1] != '\0') {
                    std::string numPart(cId + 1);
                    bool allDig = !numPart.empty() && std::all_of(numPart.begin(), numPart.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
                    if (allDig) {
                        try {
                            int v = std::stoi(numPart);
                            if (v > maxU) maxU = v;
                        } catch (...) {}
                    }
                }
            }
            sqlite3_finalize(mStmt);
        }
    }

    std::string genIdStr;
    for (int candidate = maxU + 1; candidate < maxU + 1000; ++candidate) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "U%03d", candidate);
        bool idTaken = false;
        sqlite3_stmt* chkId = nullptr;
        if (sqlite3_prepare_v2(dbConn, "SELECT 1 FROM users WHERE maNguoiDung = ? LIMIT 1;", -1, &chkId, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(chkId, 1, buf, -1, SQLITE_TRANSIENT);
            if (sqlite3_step(chkId) == SQLITE_ROW) idTaken = true;
            sqlite3_finalize(chkId);
        }
        if (!idTaken) {
            genIdStr = buf;
            break;
        }
    }

    if (genIdStr.empty()) {
        sqlite3_close(dbConn);
        posQuickRegError = "Không thể sinh mã hội viên mới.";
        return false;
    }

    std::string genCccd = "0792" + phone.substr(std::max(0, static_cast<int>(phone.size()) - 8));
    while (genCccd.size() < 12) genCccd.push_back('0');
    std::string loginAcc = "khach_" + phone;

    // Atomic transaction: insert user + customer with 0 points, Hạng Thường (no bonus points)
    sqlite3_exec(dbConn, "BEGIN IMMEDIATE TRANSACTION;", nullptr, nullptr, nullptr);

    bool okUser = false;
    {
        sqlite3_stmt* uStmt = nullptr;
        const char* qUser =
            "INSERT INTO users (maNguoiDung, hoTen, soDienThoai, email, ngaySinh, gioiTinh, cccd, taiKhoan, matKhau, vaiTro, trangThaiLamViec, trangThaiTaiKhoan) "
            "VALUES (?, ?, ?, ?, '01/01/2000', 'Nam', ?, ?, '123456', 'Customer', 'DangLam', 'HoatDong');";
        if (sqlite3_prepare_v2(dbConn, qUser, -1, &uStmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(uStmt, 1, genIdStr.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(uStmt, 2, name.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(uStmt, 3, phone.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(uStmt, 4, email.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(uStmt, 5, genCccd.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(uStmt, 6, loginAcc.c_str(), -1, SQLITE_TRANSIENT);
            okUser = (sqlite3_step(uStmt) == SQLITE_DONE);
            sqlite3_finalize(uStmt);
        }
    }

    bool okCust = false;
    if (okUser) {
        sqlite3_stmt* cStmt = nullptr;
        const char* qCust =
            "INSERT INTO customers (maKhachHang, diemTichLuy, hangThanhVien, tongChiTieu) "
            "VALUES (?, '0', 'Thuong', '0');";
        if (sqlite3_prepare_v2(dbConn, qCust, -1, &cStmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(cStmt, 1, genIdStr.c_str(), -1, SQLITE_TRANSIENT);
            okCust = (sqlite3_step(cStmt) == SQLITE_DONE);
            sqlite3_finalize(cStmt);
        }
    }

    if (okUser && okCust) {
        sqlite3_exec(dbConn, "COMMIT;", nullptr, nullptr, nullptr);
        sqlite3_close(dbConn);
    } else {
        sqlite3_exec(dbConn, "ROLLBACK;", nullptr, nullptr, nullptr);
        sqlite3_close(dbConn);
        posQuickRegError = "Lỗi lưu hội viên vào CSDL. Thao tác đã được hoàn tác.";
        return false;
    }

    // Refresh customer list and attach newly registered member to current POS order
    customerList.clear();
    db.docDanhSachUsers(customerList);

    posMemberId = genIdStr;
    posMemberName = name;
    posMemberTier = "Thuong";
    posMemberPoints = 0;
    posRedeemedPoints = 0;
    posPointsDiscount = 0.0;
    if (inputPosMemberPhone) inputPosMemberPhone->setText(phone);
    recalculatePosTotals();

    ActivityLog::ghiNhan(currentUserId, currentUserRole, "DANG_KY_NHANH_HOI_VIEN", "Đăng ký nhanh hội viên tại POS: " + name + " (" + genIdStr + " - " + phone + ")");
    posQuickRegError.clear();
    posQuickRegModalOpen = false;
    return true;
}

} // namespace UI
