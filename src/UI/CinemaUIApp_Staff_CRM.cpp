#include "../../include/UI/CinemaUIApp.h"
#include "../../include/ActivityLog.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <atomic>
#include <chrono>
#include <sqlite3.h>

namespace UI {

static std::string formatDotNumber(long long val) {
    bool neg = (val < 0);
    if (neg) val = -val;
    std::string s = std::to_string(val);
    int n = static_cast<int>(s.length()) - 3;
    while (n > 0) {
        s.insert(n, ".");
        n -= 3;
    }
    return neg ? ("-" + s) : s;
}

static std::string formatVndCurrency(long long val) {
    return formatDotNumber(val) + " VNĐ";
}

static int crmDaysInMonth(int month, int year) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 30;
    if (month == 2) {
        bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    return kDays[month - 1];
}

static std::string crmFormatDMY(int day, int month, int year) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d", day, month, year);
    return std::string(buf);
}

static void crmGetLocalToday(int& outD, int& outM, int& outY) {
    std::time_t now = std::time(nullptr);
    std::tm* lt = std::localtime(&now);
    if (lt) {
        outD = lt->tm_mday;
        outM = lt->tm_mon + 1;
        outY = lt->tm_year + 1900;
    } else {
        outD = 1; outM = 1; outY = 2026;
    }
}

static std::string crmAddLocalDays(int offsetDays) {
    std::time_t now = std::time(nullptr);
    std::tm lt{};
    if (std::tm* p = std::localtime(&now)) lt = *p;
    lt.tm_hour = 12; lt.tm_min = 0; lt.tm_sec = 0;
    lt.tm_mday += offsetDays;
    std::mktime(&lt);
    return crmFormatDMY(lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
}

static bool crmParseStrictDMY(const std::string& raw, int& outD, int& outM, int& outY) {
    std::string s = raw;
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return false;
    s = s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);

    int d = 0, m = 0, y = 0;
    char extra = 0;
    if (std::sscanf(s.c_str(), "%d/%d/%d%c", &d, &m, &y, &extra) != 3) return false;
    if (y < 1900 || y > 2100 || m < 1 || m > 12) return false;
    int maxD = crmDaysInMonth(m, y);
    if (d < 1 || d > maxD) return false;
    outD = d; outM = m; outY = y;
    return true;
}

void CinemaUIApp::setupCRMView() {
    float startX = sidebarWidth + 24.f;       // 274.f
    float pageRight = 1676.f;                 // Safe right margin so nothing clips
    float contentW = pageRight - startX;      // 1402.f

    crmSubTab = 0; // Default to "Quản lý Khách hàng" on first open
    showCrmAddModal = false;
    crmShowDetailModal = false;
    crmSelectedHistIdx = -1;
    crmCurrentPage = 0;

    crmCustAppliedQuery.clear();
    crmCustSearchDebounceTimer = 0.f;
    crmCustSearchPending = false;

    crmHistDraftDatePreset = 0; // Default: Tất cả
    crmHistAppliedDatePreset = 0;
    crmHistAppliedQuery.clear();
    crmHistAppliedTypeIdx = 0;
    crmHistAppliedFromDate.clear();
    crmHistAppliedToDate.clear();
    crmHistDateError.clear();
    crmCalPickerTarget = 0;
    int td = 1, tmM = 1, ty = 2026;
    crmGetLocalToday(td, tmM, ty);
    crmCalViewMonth = tmM;
    crmCalViewYear = ty;

    // 1. Banner button: "+ Thêm hội viên" ONLY on Sub-tab 0
    btnCrmExport.reset();

    btnCrmAddModal = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Thêm hội viên",
        sf::Vector2f(startX + contentW - 176.f, 76.f),
        sf::Vector2f(160.f, 40.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnCrmAddModal->setFontSize(Theme::scaleFont(15));
    btnCrmAddModal->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(148, 163, 184)
    );
    btnCrmAddModal->setOnClick([this]() {
        if (currentUserRole == "Admin" && crmSubTab == 0) {
            showCrmAddModal = true;
            if (inputCrmName) inputCrmName->setText("");
            if (inputCrmPhone) inputCrmPhone->setText("");
            if (inputCrmEmail) inputCrmEmail->setText("");
        }
    });

    // 2. Standardized Filter Controls (light fill & border, increased ~20% font)
    float ctrlY = 302.f;
    sf::Color fBg(248, 250, 252);
    sf::Color fBrd(203, 213, 225);
    sf::Color fFoc(2, 132, 199);
    sf::Color fTxt(15, 23, 42);
    sf::Color fPlc(148, 163, 184);

    crmSearchInput = std::make_unique<UIInputBox>(
        sf::Vector2f(startX + 16.f, ctrlY),
        sf::Vector2f(880.f, 42.f),
        "Tìm theo Mã KH, Họ tên, SĐT, Email...",
        Theme::scaleFont(15)
    );
    crmSearchInput->setColors(fBg, fBrd, fFoc, fTxt, fPlc);
    crmSearchInput->setCornerRadius(8.f);

    crmTierDropdown = std::make_unique<DropdownBox>(
        sf::Vector2f(startX + 910.f, ctrlY),
        sf::Vector2f(320.f, 42.f),
        std::vector<std::string>{"Tất cả hạng hội viên", "Hạng Thường (Standard)", "Hạng Thân Thiết / VIP"},
        0
    );
    crmTierDropdown->setLightStyle(true);
    crmTierDropdown->setFontSize(Theme::scaleFont(15));
    crmTierDropdown->setOnSelect([this](int, const std::string&) {
        if (crmSubTab == 0) {
            crmCurrentPage = 0; // Auto-filter immediately on Customer tab
        }
    });

    crmDateRangeInput.reset();

    crmFromDateInput = std::make_unique<UIInputBox>(
        sf::Vector2f(startX + 682.f, ctrlY),
        sf::Vector2f(176.f, 40.f),
        "DD/MM/YYYY",
        Theme::scaleFont(14)
    );
    crmFromDateInput->setColors(fBg, fBrd, fFoc, fTxt, fPlc);
    crmFromDateInput->setCornerRadius(8.f);
    crmFromDateInput->setText("");

    crmToDateInput = std::make_unique<UIInputBox>(
        sf::Vector2f(startX + 912.f, ctrlY),
        sf::Vector2f(176.f, 40.f),
        "DD/MM/YYYY",
        Theme::scaleFont(14)
    );
    crmToDateInput->setColors(fBg, fBrd, fFoc, fTxt, fPlc);
    crmToDateInput->setCornerRadius(8.f);
    crmToDateInput->setText("");

    btnCrmSearch = std::make_unique<RoundRectButton>(
        "Áp dụng",
        sf::Vector2f(startX + 1102.f, ctrlY),
        sf::Vector2f(132.f, 40.f),
        ButtonStyle::Primary,
        8.f
    );
    btnCrmSearch->setFontSize(Theme::scaleFont(14));
    btnCrmSearch->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(148, 163, 184)
    );
    btnCrmSearch->setOnClick([this]() {
        if (crmSubTab == 1) {
            applyCrmHistFilters();
        }
    });

    btnCrmRefresh = std::make_unique<RoundRectButton>(
        "Đặt lại lọc",
        sf::Vector2f(startX + 1244.f, ctrlY),
        sf::Vector2f(142.f, 42.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnCrmRefresh->setFontSize(Theme::scaleFont(15));
    btnCrmRefresh->setCustomColors(
        sf::Color::White,
        sf::Color(248, 250, 252),
        sf::Color(241, 245, 249),
        sf::Color(203, 213, 225)
    );
    btnCrmRefresh->setOutline(1.f, sf::Color(203, 213, 225));
    btnCrmRefresh->setTextColor(sf::Color(51, 65, 85));
    btnCrmRefresh->setOnClick([this]() {
        resetCrmFilters();
    });

    // 3. Pagination Controls (uniform 34px height, 8px radius, y = 902.f)
    btnCrmPrevPage = std::make_unique<RoundRectButton>(
        "< Trước",
        sf::Vector2f(startX + contentW - 216.f, 902.f),
        sf::Vector2f(94.f, 34.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnCrmPrevPage->setFontSize(Theme::scaleFont(14));
    btnCrmPrevPage->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnCrmPrevPage->setOutline(1.f, sf::Color(203, 213, 225));
    btnCrmPrevPage->setTextColor(sf::Color(51, 65, 85));
    btnCrmPrevPage->setOnClick([this]() {
        if (crmCurrentPage > 0) crmCurrentPage--;
    });

    btnCrmNextPage = std::make_unique<RoundRectButton>(
        "Sau >",
        sf::Vector2f(startX + contentW - 114.f, 902.f),
        sf::Vector2f(94.f, 34.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnCrmNextPage->setFontSize(Theme::scaleFont(14));
    btnCrmNextPage->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnCrmNextPage->setOutline(1.f, sf::Color(203, 213, 225));
    btnCrmNextPage->setTextColor(sf::Color(51, 65, 85));
    btnCrmNextPage->setOnClick([this]() {
        crmCurrentPage++;
    });

    // 4. Modal Dialog for Adding New Customer
    float modalW = 500.f;
    float modalH = 430.f;
    float modalX = (1728.f - modalW) / 2.f;
    float modalY = (972.f - modalH) / 2.f;

    inputCrmName = std::make_unique<UIInputBox>(
        sf::Vector2f(modalX + 30.f, modalY + 105.f),
        sf::Vector2f(modalW - 60.f, 38.f),
        "Nhập họ và tên khách hàng",
        13
    );

    inputCrmPhone = std::make_unique<UIInputBox>(
        sf::Vector2f(modalX + 30.f, modalY + 175.f),
        sf::Vector2f(modalW - 60.f, 38.f),
        "Nhập số điện thoại (10 chữ số)",
        13
    );

    inputCrmEmail = std::make_unique<UIInputBox>(
        sf::Vector2f(modalX + 30.f, modalY + 245.f),
        sf::Vector2f(modalW - 60.f, 38.f),
        "Nhập địa chỉ email (tùy chọn)",
        13
    );

    btnCrmSave = std::make_unique<RoundRectButton>(
        "Lưu hội viên",
        sf::Vector2f(modalX + modalW - 160.f, modalY + modalH - 58.f),
        sf::Vector2f(130.f, 38.f),
        ButtonStyle::Primary,
        8.f
    );
    btnCrmSave->setFontSize(Theme::scaleFont(14));
    btnCrmSave->setOnClick([this]() {
        if (currentUserRole != "Admin") {
            showCrmAddModal = false;
            return;
        }
        std::string name = inputCrmName ? inputCrmName->getText() : "";
        std::string phone = inputCrmPhone ? inputCrmPhone->getText() : "";
        std::string email = inputCrmEmail ? inputCrmEmail->getText() : "";

        if (!name.empty()) {
            name.erase(0, name.find_first_not_of(" \t\r\n"));
            if (!name.empty()) name.erase(name.find_last_not_of(" \t\r\n") + 1);
        }
        if (!email.empty()) {
            email.erase(0, email.find_first_not_of(" \t\r\n"));
            if (!email.empty()) email.erase(email.find_last_not_of(" \t\r\n") + 1);
        }
        std::string cleanPhone;
        for (char ch : phone) {
            if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n' && ch != '-') {
                cleanPhone.push_back(ch);
            }
        }
        phone = cleanPhone;

        if (name.empty() || phone.empty()) {
            if (confirmPopup) {
                confirmPopup->show("THIẾU THÔNG TIN", "Vui lòng nhập đầy đủ Họ tên và Số điện thoại hội viên!", ButtonStyle::Danger, "Đóng", "");
            }
            return;
        }

        for (const auto& c : customerList) {
            std::string existingPhone;
            for (char ch : c.getSoDienThoai()) {
                if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n' && ch != '-') {
                    existingPhone.push_back(ch);
                }
            }
            if (existingPhone == phone) {
                if (confirmPopup) {
                    confirmPopup->show("SỐ ĐIỆN THOẠI ĐÃ TỒN TẠI", "Số điện thoại này đã được đăng ký cho hội viên " + c.getHoTen() + "!", ButtonStyle::Danger, "Đóng", "");
                }
                return;
            }
        }

        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) != SQLITE_OK) {
            if (confirmPopup) {
                confirmPopup->show("LỖI CSDL", "Không thể kết nối cơ sở dữ liệu để lưu hội viên!", ButtonStyle::Danger, "Đóng", "");
            }
            return;
        }

        // Check if phone number already exists in SQLite users table (parameterized)
        bool phoneExists = false;
        std::string existingOwner = "";
        const char* qPhoneChk = "SELECT maNguoiDung, hoTen FROM users WHERE REPLACE(REPLACE(TRIM(soDienThoai), ' ', ''), '-', '') = ? LIMIT 1;";
        sqlite3_stmt* pStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, qPhoneChk, -1, &pStmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(pStmt, 1, phone.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(pStmt) == SQLITE_ROW) {
                phoneExists = true;
                const char* oName = reinterpret_cast<const char*>(sqlite3_column_text(pStmt, 1));
                const char* oId = reinterpret_cast<const char*>(sqlite3_column_text(pStmt, 0));
                existingOwner = (oName ? std::string(oName) : "") + " (" + (oId ? std::string(oId) : "") + ")";
            }
            sqlite3_finalize(pStmt);
        }

        if (phoneExists) {
            sqlite3_close(dbConn);
            if (confirmPopup) {
                confirmPopup->show(
                    "SỐ ĐIỆN THOẠI ĐÃ ĐƯỢC ĐĂNG KÝ",
                    "Số điện thoại '" + phone + "' đã tồn tại trong hệ thống thuộc về:\n" + existingOwner + "\nVui lòng kiểm tra lại số điện thoại hoặc tra cứu hội viên hiện có.",
                    ButtonStyle::Danger,
                    "Đóng",
                    ""
                );
            }
            return;
        }

        // Generate next unique padded U-ID (e.g., U006, U007, ...) from SQLite users table
        int maxU = 0;
        sqlite3_stmt* mStmt = nullptr;
        const char* qAllU = "SELECT maNguoiDung FROM users WHERE maNguoiDung LIKE 'U%';";
        if (sqlite3_prepare_v2(dbConn, qAllU, -1, &mStmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(mStmt) == SQLITE_ROW) {
                const char* cId = reinterpret_cast<const char*>(sqlite3_column_text(mStmt, 0));
                if (cId && cId[0] == 'U' && cId[1] != '\0') {
                    std::string numPart(cId + 1);
                    bool allDigits = !numPart.empty() && std::all_of(numPart.begin(), numPart.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
                    if (allDigits) {
                        try {
                            int v = std::stoi(numPart);
                            if (v > maxU) maxU = v;
                        } catch (...) {}
                    }
                }
            }
            sqlite3_finalize(mStmt);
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
            if (confirmPopup) {
                confirmPopup->show("LỖI TẠO MÃ", "Không thể sinh mã hội viên mới!", ButtonStyle::Danger, "Đóng", "");
            }
            return;
        }

        std::string genCccd = "0792" + phone.substr(std::max(0, static_cast<int>(phone.size()) - 8));
        while (genCccd.size() < 12) genCccd.push_back('0');
        std::string loginAcc = "khach_" + phone;

        // Execute unified transaction for user and customer record (0 default points, no artificial bonus)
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
            if (confirmPopup) {
                confirmPopup->show("LỖI LƯU HỘI VIÊN", "Không thể ghi nhận hội viên vào CSDL. Thao tác đã được hoàn tác!", ButtonStyle::Danger, "Đóng", "");
            }
            return;
        }

        ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_HOI_VIEN", "Thêm mới hội viên " + name + " (" + genIdStr + " - " + phone + ")");
        showCrmAddModal = false;
        reloadCRMData();

        if (confirmPopup) {
            confirmPopup->show("ĐĂNG KÝ THÀNH CÔNG", "Hội viên " + name + " (" + genIdStr + ") đã được tạo thành công với 0 điểm tích lũy.", ButtonStyle::Primary, "Đóng", "");
        }
    });

    btnCrmCancel = std::make_unique<RoundRectButton>(
        "Hủy bỏ",
        sf::Vector2f(modalX + modalW - 275.f, modalY + modalH - 58.f),
        sf::Vector2f(105.f, 38.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnCrmCancel->setFontSize(Theme::scaleFont(14));
    btnCrmCancel->setOnClick([this]() {
        showCrmAddModal = false;
    });

    reloadCRMData();
}

void CinemaUIApp::reloadCRMData() {
    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK) {
        sqlite3_exec(dbConn, "CREATE UNIQUE INDEX IF NOT EXISTS idx_users_maNguoiDung ON users (maNguoiDung);", nullptr, nullptr, nullptr);
        sqlite3_exec(dbConn, "CREATE UNIQUE INDEX IF NOT EXISTS idx_customers_maKhachHang ON customers (maKhachHang);", nullptr, nullptr, nullptr);

        // Load crmPointHistoryList joined with users
        crmPointHistoryList.clear();
        const char* qHist =
            "SELECT h.maGiaoDichDiem, h.maKhachHang, u.hoTen, u.soDienThoai, h.loaiGiaoDich, h.soDiem, h.noiDung, h.thoiGian "
            "FROM customer_points_history h "
            "LEFT JOIN users u ON h.maKhachHang = u.maNguoiDung;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, qHist, -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                auto colStr = [&](int c) -> std::string {
                    const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, c));
                    return p ? std::string(p) : "";
                };
                CrmPointHistoryRecord rec;
                rec.maGiaoDich = colStr(0);
                rec.maKhachHang = colStr(1);
                rec.hoTen = colStr(2);
                rec.soDienThoai = colStr(3);
                rec.loaiGiaoDich = colStr(4);
                try {
                    rec.soDiem = std::stoi(colStr(5));
                } catch (...) {
                    rec.soDiem = 0;
                }
                rec.noiDung = colStr(6);
                rec.thoiGian = colStr(7);

                if (rec.hoTen.empty()) rec.hoTen = "Khách thành viên";
                rec.aliasTag = "(" + rec.maKhachHang + ")";

                crmPointHistoryList.push_back(rec);
            }
            sqlite3_finalize(stmt);
        }

        sqlite3_close(dbConn);
    }

    customerList.clear();
    db.docDanhSachUsers(customerList);

    // Link GiaoDichDiem into Customer objects via Customer::themGiaoDich
    for (auto& cust : customerList) {
        cust.capNhatHangThanhVien();
        for (const auto& r : crmPointHistoryList) {
            if (r.maKhachHang == cust.getMaKH()) {
                cust.themGiaoDich(GiaoDichDiem(r.maGiaoDich, r.maKhachHang, r.loaiGiaoDich, r.soDiem, r.noiDung, r.thoiGian));
            }
        }
    }
}

void CinemaUIApp::switchCrmSubTab(int newSubTab) {
    float startX = sidebarWidth + 24.f;
    float ctrlY = 302.f;

    crmSubTab = (newSubTab == 1) ? 1 : 0;
    crmCurrentPage = 0;
    crmShowDetailModal = false;
    crmSelectedHistIdx = -1;
    crmCalPickerTarget = 0;
    crmHistDateError.clear();

    if (crmSubTab == 0) {
        if (crmSearchInput) {
            crmSearchInput->setPosition(sf::Vector2f(startX + 16.f, ctrlY));
            crmSearchInput->setSize(sf::Vector2f(880.f, 42.f));
            crmSearchInput->setPlaceholder("Tìm theo Mã KH, Họ tên, SĐT, Email...");
            crmSearchInput->setFontSize(Theme::scaleFont(15));
            crmSearchInput->setText(crmCustAppliedQuery);
        }
        if (crmTierDropdown) {
            crmTierDropdown->setPosition(sf::Vector2f(startX + 910.f, ctrlY));
            crmTierDropdown->setSize(sf::Vector2f(320.f, 42.f));
            crmTierDropdown->setFontSize(Theme::scaleFont(15));
            crmTierDropdown->setOptions({"Tất cả hạng hội viên", "Hạng Thường (Standard)", "Hạng Thân Thiết / VIP"}, 0);
        }
        if (btnCrmRefresh) {
            btnCrmRefresh->setPosition(sf::Vector2f(startX + 1244.f, ctrlY));
            btnCrmRefresh->setSize(sf::Vector2f(142.f, 42.f));
            btnCrmRefresh->setFontSize(Theme::scaleFont(15));
        }
    } else {
        if (crmSearchInput) {
            crmSearchInput->setPosition(sf::Vector2f(startX + 16.f, ctrlY));
            crmSearchInput->setSize(sf::Vector2f(400.f, 40.f));
            crmSearchInput->setPlaceholder("Tìm Mã GD, Tên khách, SĐT, Nội dung...");
            crmSearchInput->setFontSize(Theme::scaleFont(14));
            crmSearchInput->setText(crmHistAppliedQuery);
        }
        if (crmTierDropdown) {
            crmTierDropdown->setPosition(sf::Vector2f(startX + 428.f, ctrlY));
            crmTierDropdown->setSize(sf::Vector2f(208.f, 40.f));
            crmTierDropdown->setFontSize(Theme::scaleFont(14));
            crmTierDropdown->setOptions({"Tất cả loại GD", "+ Tích điểm", "- Đổi điểm"}, crmHistAppliedTypeIdx);
        }
        if (crmFromDateInput) {
            crmFromDateInput->setPosition(sf::Vector2f(startX + 682.f, ctrlY));
            crmFromDateInput->setSize(sf::Vector2f(176.f, 40.f));
            crmFromDateInput->setRightInset(34.f);
            crmFromDateInput->setText(crmHistAppliedFromDate);
        }
        if (crmToDateInput) {
            crmToDateInput->setPosition(sf::Vector2f(startX + 912.f, ctrlY));
            crmToDateInput->setSize(sf::Vector2f(176.f, 40.f));
            crmToDateInput->setRightInset(34.f);
            crmToDateInput->setText(crmHistAppliedToDate);
        }
        if (btnCrmSearch) {
            btnCrmSearch->setPosition(sf::Vector2f(startX + 1102.f, ctrlY));
            btnCrmSearch->setSize(sf::Vector2f(130.f, 40.f));
            btnCrmSearch->setFontSize(Theme::scaleFont(14));
        }
        if (btnCrmRefresh) {
            btnCrmRefresh->setPosition(sf::Vector2f(startX + 1244.f, ctrlY));
            btnCrmRefresh->setSize(sf::Vector2f(142.f, 40.f));
            btnCrmRefresh->setFontSize(Theme::scaleFont(14));
        }
        crmHistDraftDatePreset = crmHistAppliedDatePreset;
    }
}

void CinemaUIApp::applyCrmHistPreset(int preset) {
    // Only updates DRAFT fields; table is NOT filtered until user clicks "Áp dụng"
    crmHistDraftDatePreset = preset;
    crmHistDateError.clear();
    crmCalPickerTarget = 0;

    int td = 1, tmM = 1, ty = 2026;
    crmGetLocalToday(td, tmM, ty);
    std::string todayStr = crmFormatDMY(td, tmM, ty);

    std::string fromStr = "";
    std::string toStr = "";
    if (preset == 1) { // Hôm nay
        fromStr = todayStr;
        toStr = todayStr;
    } else if (preset == 2) { // 7 ngày
        fromStr = crmAddLocalDays(-6);
        toStr = todayStr;
    } else if (preset == 3) { // 30 ngày
        fromStr = crmAddLocalDays(-29);
        toStr = todayStr;
    } else if (preset == 4) { // Tháng này
        fromStr = crmFormatDMY(1, tmM, ty);
        toStr = todayStr;
    } // preset == 0 (Tất cả): empty fromStr / toStr

    if (crmFromDateInput) crmFromDateInput->setText(fromStr);
    if (crmToDateInput) crmToDateInput->setText(toStr);
}

bool CinemaUIApp::applyCrmHistFilters() {
    auto trimCopy = [](std::string s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return std::string();
        return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
    };

    std::string rawFrom = crmFromDateInput ? trimCopy(crmFromDateInput->getText()) : "";
    std::string rawTo = crmToDateInput ? trimCopy(crmToDateInput->getText()) : "";

    int fD = 0, fM = 0, fY = 0;
    int tD = 0, tM = 0, tY = 0;
    int fromKey = 0, toKey = 0;

    if (!rawFrom.empty()) {
        if (!crmParseStrictDMY(rawFrom, fD, fM, fY)) {
            crmHistDateError = "Từ ngày không hợp lệ. Vui lòng chọn hoặc nhập đúng DD/MM/YYYY.";
            return false;
        }
        rawFrom = crmFormatDMY(fD, fM, fY);
        fromKey = fY * 10000 + fM * 100 + fD;
    }
    if (!rawTo.empty()) {
        if (!crmParseStrictDMY(rawTo, tD, tM, tY)) {
            crmHistDateError = "Đến ngày không hợp lệ. Vui lòng chọn hoặc nhập đúng DD/MM/YYYY.";
            return false;
        }
        rawTo = crmFormatDMY(tD, tM, tY);
        toKey = tY * 10000 + tM * 100 + tD;
    }
    if (fromKey > 0 && toKey > 0 && fromKey > toKey) {
        crmHistDateError = "Khoảng ngày không hợp lệ: Từ ngày không được lớn hơn Đến ngày.";
        return false;
    }

    crmHistDateError.clear();
    crmCalPickerTarget = 0;
    if (crmFromDateInput) crmFromDateInput->setText(rawFrom);
    if (crmToDateInput) crmToDateInput->setText(rawTo);

    crmHistAppliedQuery = crmSearchInput ? crmSearchInput->getText() : "";
    crmHistAppliedTypeIdx = crmTierDropdown ? crmTierDropdown->getSelectedIndex() : 0;
    crmHistAppliedFromDate = rawFrom;
    crmHistAppliedToDate = rawTo;
    crmHistAppliedDatePreset = (rawFrom.empty() && rawTo.empty()) ? 0 : crmHistDraftDatePreset;
    crmCurrentPage = 0;
    return true;
}

void CinemaUIApp::resetCrmFilters() {
    if (crmSearchInput) crmSearchInput->setText("");
    if (crmTierDropdown) crmTierDropdown->setSelectedIndex(0);
    crmCurrentPage = 0;
    crmShowDetailModal = false;
    crmSelectedHistIdx = -1;
    crmCalPickerTarget = 0;
    crmHistDateError.clear();

    if (crmSubTab == 0) {
        crmCustAppliedQuery.clear();
        crmCustSearchPending = false;
        crmCustSearchDebounceTimer = 0.f;
    } else {
        if (crmFromDateInput) crmFromDateInput->setText("");
        if (crmToDateInput) crmToDateInput->setText("");
        crmHistDraftDatePreset = 0;
        crmHistAppliedDatePreset = 0;
        crmHistAppliedQuery.clear();
        crmHistAppliedTypeIdx = 0;
        crmHistAppliedFromDate.clear();
        crmHistAppliedToDate.clear();
    }
    reloadCRMData();
}

void CinemaUIApp::openCrmDatePicker(int target) {
    if (crmCalPickerTarget == target) {
        crmCalPickerTarget = 0;
        return;
    }
    crmCalPickerTarget = target;
    int td = 1, tmM = 1, ty = 2026;
    crmGetLocalToday(td, tmM, ty);
    std::string curVal = (target == 1 && crmFromDateInput) ? crmFromDateInput->getText()
                       : (target == 2 && crmToDateInput) ? crmToDateInput->getText() : "";
    int d = 0, m = 0, y = 0;
    if (crmParseStrictDMY(curVal, d, m, y)) {
        crmCalViewMonth = m;
        crmCalViewYear = y;
    } else {
        crmCalViewMonth = tmM;
        crmCalViewYear = ty;
    }
}

bool CinemaUIApp::handleCrmDatePickerClick(sf::Vector2f mousePos) {
    if (crmCalPickerTarget != 1 && crmCalPickerTarget != 2) return false;

    float startX = sidebarWidth + 24.f;
    float popW = 292.f;
    float popH = 304.f;
    float popX = (crmCalPickerTarget == 1) ? (startX + 682.f) : (startX + 912.f);
    if (popX + popW > 1676.f) popX = 1676.f - popW;
    float popY = 346.f;

    // Outside click closes calendar popup
    if (mousePos.x < popX || mousePos.x > popX + popW || mousePos.y < popY || mousePos.y > popY + popH) {
        crmCalPickerTarget = 0;
        return false;
    }

    // Prev month (<)
    if (mousePos.x >= popX + 12.f && mousePos.x <= popX + 42.f && mousePos.y >= popY + 12.f && mousePos.y <= popY + 40.f) {
        crmCalViewMonth--;
        if (crmCalViewMonth < 1) { crmCalViewMonth = 12; crmCalViewYear--; }
        return true;
    }
    // Next month (>)
    if (mousePos.x >= popX + popW - 42.f && mousePos.x <= popX + popW - 12.f && mousePos.y >= popY + 12.f && mousePos.y <= popY + 40.f) {
        crmCalViewMonth++;
        if (crmCalViewMonth > 12) { crmCalViewMonth = 1; crmCalViewYear++; }
        return true;
    }

    // Calendar day cells (6 rows x 7 cols)
    std::tm firstDay{};
    firstDay.tm_year = crmCalViewYear - 1900;
    firstDay.tm_mon = crmCalViewMonth - 1;
    firstDay.tm_mday = 1;
    firstDay.tm_hour = 12;
    std::mktime(&firstDay);
    int mondayOffset = (firstDay.tm_wday + 6) % 7; // Mon=0..Sun=6
    int totalDays = crmDaysInMonth(crmCalViewMonth, crmCalViewYear);

    float gridX = popX + 12.f;
    float gridY = popY + 78.f;
    float cellW = 38.f;
    float cellH = 30.f;

    for (int d = 1; d <= totalDays; ++d) {
        int slot = mondayOffset + (d - 1);
        int row = slot / 7;
        int col = slot % 7;
        float cx = gridX + static_cast<float>(col) * cellW;
        float cy = gridY + static_cast<float>(row) * cellH;
        if (mousePos.x >= cx && mousePos.x <= cx + cellW && mousePos.y >= cy && mousePos.y <= cy + cellH) {
            std::string picked = crmFormatDMY(d, crmCalViewMonth, crmCalViewYear);
            if (crmCalPickerTarget == 1 && crmFromDateInput) crmFromDateInput->setText(picked);
            if (crmCalPickerTarget == 2 && crmToDateInput) crmToDateInput->setText(picked);
            crmHistDraftDatePreset = -1; // Custom draft range
            crmHistDateError.clear();
            crmCalPickerTarget = 0;
            return true;
        }
    }

    // Footer buttons: Hôm nay | Xóa | Đóng
    float fY = popY + popH - 38.f;
    if (mousePos.y >= fY && mousePos.y <= fY + 28.f) {
        if (mousePos.x >= popX + 12.f && mousePos.x <= popX + 94.f) {
            int td = 1, tmM = 1, ty = 2026;
            crmGetLocalToday(td, tmM, ty);
            std::string picked = crmFormatDMY(td, tmM, ty);
            if (crmCalPickerTarget == 1 && crmFromDateInput) crmFromDateInput->setText(picked);
            if (crmCalPickerTarget == 2 && crmToDateInput) crmToDateInput->setText(picked);
            crmHistDraftDatePreset = -1;
            crmHistDateError.clear();
            crmCalPickerTarget = 0;
            return true;
        }
        if (mousePos.x >= popX + 102.f && mousePos.x <= popX + 162.f) {
            if (crmCalPickerTarget == 1 && crmFromDateInput) crmFromDateInput->setText("");
            if (crmCalPickerTarget == 2 && crmToDateInput) crmToDateInput->setText("");
            crmHistDraftDatePreset = -1;
            crmHistDateError.clear();
            crmCalPickerTarget = 0;
            return true;
        }
        if (mousePos.x >= popX + popW - 76.f && mousePos.x <= popX + popW - 12.f) {
            crmCalPickerTarget = 0;
            return true;
        }
    }
    return true;
}

void CinemaUIApp::renderCRMView() {
    float contentAreaW = 1728.f - sidebarWidth;
    float contentAreaH = 972.f;
    float startX = sidebarWidth + 24.f;       // 274.f
    float pageRight = 1676.f;                 // Safe right margin so staff name & buttons never clip
    float contentW = pageRight - startX;      // 1402.f

    // Background Canvas (#f8fafc)
    sf::RectangleShape bgRect(sf::Vector2f(contentAreaW, contentAreaH));
    bgRect.setPosition(sidebarWidth, 0.f);
    bgRect.setFillColor(sf::Color(248, 250, 252));
    window.draw(bgRect);

    auto scaleCrmFont = [](unsigned int sz) -> unsigned int {
        return static_cast<unsigned int>(std::round(static_cast<float>(sz * Theme::scaleFont(1)) * 1.12f));
    };

    auto drawTxt = [&](const std::string& text, float x, float y, unsigned int size, const sf::Color& color, bool bold = false) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scaleCrmFont(size));
        t.setFillColor(color);
        if (bold) t.setStyle(sf::Text::Bold);
        t.setString(toSfString(text));
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawRightTxt = [&](const std::string& text, float rightX, float y, unsigned int size, const sf::Color& color, bool bold = false) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scaleCrmFont(size));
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
        t.setCharacterSize(scaleCrmFont(size));
        t.setFillColor(color);
        if (bold) t.setStyle(sf::Text::Bold);
        t.setString(toSfString(text));
        sf::FloatRect b = t.getLocalBounds();
        t.setPosition(std::round(cx - b.width / 2.f - b.left), std::round(cy - b.height / 2.f - b.top));
        window.draw(t);
    };

    // ==========================================
    // 1. TOP BAR (y = 0..56, enlarged CINESTAR, no "POS & CRM", cleanly right-aligned staff info)
    // ==========================================
    float topH = 56.f;
    sf::RectangleShape topBar(sf::Vector2f(contentAreaW, topH));
    topBar.setPosition(sidebarWidth, 0.f);
    topBar.setFillColor(sf::Color::White);
    window.draw(topBar);

    sf::RectangleShape topDiv(sf::Vector2f(contentAreaW, 1.f));
    topDiv.setPosition(sidebarWidth, topH - 1.f);
    topDiv.setFillColor(sf::Color(226, 232, 240));
    window.draw(topDiv);

    // Left: Enlarged CINESTAR only (no "POS & CRM")
    drawTxt("CINESTAR", startX, 14.f, 22, sf::Color(15, 23, 42), true);

    // Right: Dynamically right-aligned staff name + role pill (flush to pageRight = 1676.f)
    std::string greetName = currentUserName.empty() ? "Nhân viên" : currentUserName;
    for (const auto& u : staffUserList) {
        if (u.maNguoiDung == currentUserId && !u.hoTen.empty()) {
            greetName = u.hoTen;
            break;
        }
    }
    sf::Text tGreet(toSfString(greetName), Theme::FontPrimary, Theme::scaleFont(15));
    tGreet.setStyle(sf::Text::Bold);
    float nameW = tGreet.getLocalBounds().width;
    float nameX = pageRight - nameW;
    drawTxt(greetName, nameX, 18.f, 15, sf::Color(15, 23, 42), true);

    std::string roleLbl = (currentUserRole == "Admin") ? "Quản trị viên" : "Nhân viên";
    float rolePillW = 104.f;
    float rolePillX = nameX - 14.f - rolePillW;
    RoundedRectRenderer::render(window, sf::Vector2f(rolePillX, 13.f), sf::Vector2f(rolePillW, 30.f), 15.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
    drawCenteredTxt(roleLbl, rolePillX + rolePillW * 0.5f, 28.f, 13, sf::Color(2, 132, 199), true);

    // ==========================================
    // 2. CLEAN COMPACT BANNER (y = 66.f, h = 60.f)
    // ==========================================
    float heroY = 66.f;
    float heroH = 60.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(startX, heroY),
        sf::Vector2f(contentW, heroH),
        12.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    RoundedRectRenderer::render(window, sf::Vector2f(startX + 18.f, heroY + 14.f), sf::Vector2f(32.f, 32.f), 8.f, sf::Color(2, 132, 199));
    sf::CircleShape starRing(9.f);
    starRing.setFillColor(sf::Color::Transparent);
    starRing.setOutlineThickness(1.6f);
    starRing.setOutlineColor(sf::Color::White);
    starRing.setPosition(startX + 25.f, heroY + 21.f);
    window.draw(starRing);

    drawTxt("QUẢN LÝ KHÁCH HÀNG & CRM", startX + 62.f, heroY + 16.f, 21, sf::Color(15, 23, 42), true);

    // Hide "+ Thêm hội viên" for Staff; keep Admin permission intact
    if (currentUserRole == "Admin" && crmSubTab == 0 && btnCrmAddModal) {
        btnCrmAddModal->setText("+ Thêm hội viên");
        btnCrmAddModal->draw(window);
    }

    // ==========================================
    // 3. SUB-TAB SWITCHER BAR (y = 136.f, h = 48.f — no server status clutter)
    // ==========================================
    float tabBarY = 136.f;
    float tabBarH = 48.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(startX, tabBarY),
        sf::Vector2f(contentW, tabBarH),
        10.f,
        sf::Color(241, 245, 249),
        1.f,
        sf::Color(226, 232, 240)
    );

    float tab0X = startX + 8.f;
    float tabW = 212.f;
    float tabH = 36.f;
    if (crmSubTab == 0) {
        RoundedRectRenderer::render(window, sf::Vector2f(tab0X, tabBarY + 6.f), sf::Vector2f(tabW, tabH), 8.f, sf::Color::White, 1.f, sf::Color(203, 213, 225));
    }
    drawCenteredTxt("Quản lý Khách hàng", tab0X + tabW * 0.5f, tabBarY + 24.f, 14, crmSubTab == 0 ? sf::Color(2, 132, 199) : sf::Color(71, 85, 105), true);

    float tab1X = tab0X + tabW + 8.f;
    if (crmSubTab == 1) {
        RoundedRectRenderer::render(window, sf::Vector2f(tab1X, tabBarY + 6.f), sf::Vector2f(tabW, tabH), 8.f, sf::Color::White, 1.f, sf::Color(203, 213, 225));
    }
    drawCenteredTxt("Lịch sử tích điểm", tab1X + tabW * 0.5f, tabBarY + 24.f, 14, crmSubTab == 1 ? sf::Color(2, 132, 199) : sf::Color(71, 85, 105), true);

    // ==========================================
    // 4. THREE COMPACT KPI CARDS (y = 194.f, h = 88.f — ~20% larger typography, no small notes)
    // ==========================================
    float kpiY = 194.f;
    float kpiH = 88.f;
    float kpiGap = 16.f;
    float kpiW = (contentW - 2.f * kpiGap) / 3.f;

    long long totalAccumulatedPts = 0;
    long long totalRedeemedPts = 0;
    int totalPointTx = static_cast<int>(crmPointHistoryList.size());

    for (const auto& r : crmPointHistoryList) {
        if (r.loaiGiaoDich == "DoiDiem") totalRedeemedPts += r.soDiem;
        else totalAccumulatedPts += r.soDiem;
    }

    if (crmSubTab == 1) {
        float c1X = startX;
        RoundedRectRenderer::render(window, sf::Vector2f(c1X, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("TỔNG ĐIỂM ĐÃ TÍCH", c1X + 20.f, kpiY + 14.f, 13, sf::Color(100, 116, 139), true);
        drawTxt("+" + formatDotNumber(totalAccumulatedPts) + " điểm", c1X + 20.f, kpiY + 40.f, 27, sf::Color(5, 150, 105), true);

        float c2X = startX + kpiW + kpiGap;
        RoundedRectRenderer::render(window, sf::Vector2f(c2X, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("TỔNG ĐIỂM ĐÃ ĐỔI", c2X + 20.f, kpiY + 14.f, 13, sf::Color(100, 116, 139), true);
        drawTxt("-" + formatDotNumber(totalRedeemedPts) + " điểm", c2X + 20.f, kpiY + 40.f, 27, sf::Color(225, 29, 72), true);

        float c3X = startX + 2.f * (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(c3X, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("TỔNG GIAO DỊCH ĐIỂM", c3X + 20.f, kpiY + 14.f, 13, sf::Color(100, 116, 139), true);
        drawTxt(formatDotNumber(totalPointTx) + " giao dịch", c3X + 20.f, kpiY + 40.f, 27, sf::Color(15, 23, 42), true);
    } else {
        long long activePts = 0;
        long long totalSpent = 0;
        for (const auto& c : customerList) {
            activePts += c.getDiemTichLuy();
            totalSpent += c.getTongChiTieu();
        }

        float c1X = startX;
        RoundedRectRenderer::render(window, sf::Vector2f(c1X, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("TỔNG HỘI VIÊN", c1X + 20.f, kpiY + 14.f, 13, sf::Color(100, 116, 139), true);
        drawTxt(formatDotNumber(static_cast<long long>(customerList.size())) + " hội viên", c1X + 20.f, kpiY + 40.f, 27, sf::Color(2, 132, 199), true);

        float c2X = startX + kpiW + kpiGap;
        RoundedRectRenderer::render(window, sf::Vector2f(c2X, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("ĐIỂM ĐANG LƯU HÀNH", c2X + 20.f, kpiY + 14.f, 13, sf::Color(100, 116, 139), true);
        drawTxt(formatDotNumber(activePts) + " điểm", c2X + 20.f, kpiY + 40.f, 27, sf::Color(5, 150, 105), true);

        float c3X = startX + 2.f * (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(c3X, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("TỔNG CHI TIÊU HỘI VIÊN", c3X + 20.f, kpiY + 14.f, 13, sf::Color(100, 116, 139), true);
        drawTxt(formatVndCurrency(totalSpent), c3X + 20.f, kpiY + 40.f, 27, sf::Color(15, 23, 42), true);
    }

    // ==========================================
    // 5. SEARCH & FILTER BAR CARD
    // ==========================================
    float filterCardY = 292.f;
    float filterCardH = (crmSubTab == 1) ? 102.f : 62.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(startX, filterCardY),
        sf::Vector2f(contentW, filterCardH),
        10.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    if (crmSubTab == 0) {
        // Sub-tab 0: Auto-filter (Search + Tier Dropdown + Đặt lại lọc, NO "Áp dụng" button)
        if (crmSearchInput) crmSearchInput->draw(window);
        if (crmTierDropdown) crmTierDropdown->draw(window);
        if (btnCrmRefresh) btnCrmRefresh->draw(window);
    } else {
        // Sub-tab 1: Row 1 — Search + Type Dropdown + Từ ngày / Đến ngày + Áp dụng + Đặt lại lọc
        if (crmSearchInput) crmSearchInput->draw(window);
        if (crmTierDropdown) crmTierDropdown->draw(window);

        drawTxt("Từ:", startX + 648.f, 312.f, 14, sf::Color(71, 85, 105), true);
        if (crmFromDateInput) crmFromDateInput->draw(window);
        // Calendar trigger button inside right side of Từ ngày
        float cal1X = startX + 682.f + 176.f - 32.f;
        RoundedRectRenderer::render(window, sf::Vector2f(cal1X, 306.f), sf::Vector2f(28.f, 32.f), 6.f,
            crmCalPickerTarget == 1 ? sf::Color(224, 242, 254) : sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
        // Simple geometric calendar icon
        sf::RectangleShape ic1(sf::Vector2f(14.f, 12.f));
        ic1.setPosition(cal1X + 7.f, 317.f);
        ic1.setFillColor(sf::Color::Transparent);
        ic1.setOutlineThickness(1.4f);
        ic1.setOutlineColor(sf::Color(2, 132, 199));
        window.draw(ic1);
        sf::RectangleShape ic1Top(sf::Vector2f(14.f, 3.5f));
        ic1Top.setPosition(cal1X + 7.f, 317.f);
        ic1Top.setFillColor(sf::Color(2, 132, 199));
        window.draw(ic1Top);

        drawTxt("Đến:", startX + 868.f, 312.f, 14, sf::Color(71, 85, 105), true);
        if (crmToDateInput) crmToDateInput->draw(window);
        float cal2X = startX + 912.f + 176.f - 32.f;
        RoundedRectRenderer::render(window, sf::Vector2f(cal2X, 306.f), sf::Vector2f(28.f, 32.f), 6.f,
            crmCalPickerTarget == 2 ? sf::Color(224, 242, 254) : sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
        sf::RectangleShape ic2(sf::Vector2f(14.f, 12.f));
        ic2.setPosition(cal2X + 7.f, 317.f);
        ic2.setFillColor(sf::Color::Transparent);
        ic2.setOutlineThickness(1.4f);
        ic2.setOutlineColor(sf::Color(2, 132, 199));
        window.draw(ic2);
        sf::RectangleShape ic2Top(sf::Vector2f(14.f, 3.5f));
        ic2Top.setPosition(cal2X + 7.f, 317.f);
        ic2Top.setFillColor(sf::Color(2, 132, 199));
        window.draw(ic2Top);

        if (btnCrmSearch) btnCrmSearch->draw(window);
        if (btnCrmRefresh) btnCrmRefresh->draw(window);

        // Row 2 — Date Presets + Validation Error / Draft Pending Notice
        float presetY = 352.f;
        drawTxt("Khoảng thời gian:", startX + 16.f, presetY + 7.f, 13, sf::Color(71, 85, 105), true);

        const char* presetLabels[5] = {"Tất cả", "Hôm nay", "7 ngày", "30 ngày", "Tháng này"};
        const float presetWidths[5] = {80.f, 94.f, 80.f, 88.f, 106.f};
        float px = startX + 150.f;
        for (int p = 0; p < 5; ++p) {
            bool activeP = (crmHistDraftDatePreset == p);
            RoundedRectRenderer::render(
                window,
                sf::Vector2f(px, presetY),
                sf::Vector2f(presetWidths[p], 32.f),
                8.f,
                activeP ? sf::Color(2, 132, 199) : sf::Color(248, 250, 252),
                1.f,
                activeP ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225)
            );
            drawCenteredTxt(presetLabels[p], px + presetWidths[p] * 0.5f, presetY + 16.f, 13,
                activeP ? sf::Color::White : sf::Color(51, 65, 85), true);
            px += presetWidths[p] + 8.f;
        }

        if (!crmHistDateError.empty()) {
            drawRightTxt(crmHistDateError, startX + contentW - 16.f, presetY + 7.f, 13, sf::Color(220, 38, 38), true);
        } else {
            std::string curQ = crmSearchInput ? crmSearchInput->getText() : "";
            int curT = crmTierDropdown ? crmTierDropdown->getSelectedIndex() : 0;
            std::string curF = crmFromDateInput ? crmFromDateInput->getText() : "";
            std::string curTo = crmToDateInput ? crmToDateInput->getText() : "";
            bool hasDraftChanges = (curQ != crmHistAppliedQuery || curT != crmHistAppliedTypeIdx ||
                                    curF != crmHistAppliedFromDate || curTo != crmHistAppliedToDate);
            if (hasDraftChanges) {
                drawRightTxt("Có thay đổi bộ lọc chưa áp dụng — nhấn \"Áp dụng\" để lọc", startX + contentW - 16.f, presetY + 7.f, 13, sf::Color(180, 83, 9), true);
            }
        }
    }

    // ==========================================
    // 6. MAIN DATA TABLE CARD
    // ==========================================
    float tableCardY = (crmSubTab == 1) ? 404.f : 364.f;
    float tableCardH = 946.f - tableCardY;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(startX, tableCardY),
        sf::Vector2f(contentW, tableCardH),
        12.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );

    if (crmSubTab == 1) {
        // Filter strictly by APPLIED filter state
        std::string q = crmHistAppliedQuery;
        std::transform(q.begin(), q.end(), q.begin(), ::tolower);
        int filterIdx = crmHistAppliedTypeIdx;

        int fromKey = crmHistAppliedFromDate.empty() ? 0 : DateFormat::dateKey(crmHistAppliedFromDate);
        int toKey = crmHistAppliedToDate.empty() ? 0 : DateFormat::dateKey(crmHistAppliedToDate);

        std::vector<int> filteredHistIndices;
        for (size_t idx = 0; idx < crmPointHistoryList.size(); ++idx) {
            const auto& r = crmPointHistoryList[idx];
            if (filterIdx == 1 && r.loaiGiaoDich != "TichDiem") continue;
            if (filterIdx == 2 && r.loaiGiaoDich != "DoiDiem") continue;

            if ((fromKey > 0 || toKey > 0) && !r.thoiGian.empty()) {
                std::string recDatePart = r.thoiGian;
                size_t sp = recDatePart.find(' ');
                if (sp != std::string::npos) recDatePart = recDatePart.substr(0, sp);
                int rKey = DateFormat::dateKey(recDatePart);
                if (rKey > 0) {
                    if (fromKey > 0 && rKey < fromKey) continue;
                    if (toKey > 0 && rKey > toKey) continue;
                }
            }

            if (!q.empty()) {
                std::string hay = r.maGiaoDich + " " + r.maKhachHang + " " + r.hoTen + " " + r.soDienThoai + " " + r.noiDung;
                std::transform(hay.begin(), hay.end(), hay.begin(), ::tolower);
                if (hay.find(q) == std::string::npos) continue;
            }
            filteredHistIndices.push_back(static_cast<int>(idx));
        }

        int rowsPerPage = 7;
        int totalPages = std::max(1, static_cast<int>((filteredHistIndices.size() + rowsPerPage - 1) / rowsPerPage));
        if (crmCurrentPage >= totalPages) crmCurrentPage = totalPages - 1;
        if (crmCurrentPage < 0) crmCurrentPage = 0;

        int startIdx = crmCurrentPage * rowsPerPage;
        int endIdx = std::min(startIdx + rowsPerPage, static_cast<int>(filteredHistIndices.size()));

        // Table Title (no small hint text on the right)
        drawTxt("NHẬT KÝ GIAO DỊCH ĐIỂM THÀNH VIÊN", startX + 20.f, tableCardY + 13.f, 16, sf::Color(15, 23, 42), true);

        float thY = tableCardY + 44.f;
        float thH = 42.f;
        sf::RectangleShape thBg(sf::Vector2f(contentW - 2.f, thH));
        thBg.setPosition(startX + 1.f, thY);
        thBg.setFillColor(sf::Color(248, 250, 252));
        window.draw(thBg);

        sf::RectangleShape thTopLine(sf::Vector2f(contentW - 2.f, 1.f));
        thTopLine.setPosition(startX + 1.f, thY);
        thTopLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(thTopLine);

        sf::RectangleShape thBotLine(sf::Vector2f(contentW - 2.f, 1.f));
        thBotLine.setPosition(startX + 1.f, thY + thH);
        thBotLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(thBotLine);

        float col0X = startX + 20.f;      // MÃ GD
        float col1X = startX + 132.f;     // KHÁCH HÀNG (clean name only, no duplicate aliasTag)
        float col2X = startX + 344.f;     // SỐ ĐIỆN THOẠI
        float col3X = startX + 498.f;     // LOẠI GIAO DỊCH
        float col4Right = startX + 768.f; // SỐ ĐIỂM (right-aligned, single line)
        float col5X = startX + 794.f;     // NỘI DUNG
        float col6Right = startX + contentW - 20.f; // THỜI GIAN

        drawTxt("MÃ GD", col0X, thY + 12.f, 13, sf::Color(71, 85, 105), true);
        drawTxt("KHÁCH HÀNG", col1X, thY + 12.f, 13, sf::Color(71, 85, 105), true);
        drawTxt("SỐ ĐIỆN THOẠI", col2X, thY + 12.f, 13, sf::Color(71, 85, 105), true);
        drawTxt("LOẠI GIAO DỊCH", col3X, thY + 12.f, 13, sf::Color(71, 85, 105), true);
        drawRightTxt("SỐ ĐIỂM", col4Right, thY + 12.f, 13, sf::Color(71, 85, 105), true);
        drawTxt("NỘI DUNG", col5X, thY + 12.f, 13, sf::Color(71, 85, 105), true);
        drawRightTxt("THỜI GIAN", col6Right, thY + 12.f, 13, sf::Color(71, 85, 105), true);

        float rowStartY = thY + thH;
        float rowH = 52.f;
        sf::Vector2f mPos = window.mapPixelToCoords(sf::Mouse::getPosition(window));

        if (filteredHistIndices.empty()) {
            drawCenteredTxt("Không có giao dịch điểm nào phù hợp với bộ lọc hiện tại.", startX + contentW * 0.5f, rowStartY + 140.f, 15, sf::Color(100, 116, 139));
        }

        for (int i = startIdx; i < endIdx; ++i) {
            int realIdx = filteredHistIndices[i];
            const auto& r = crmPointHistoryList[realIdx];
            float ry = rowStartY + static_cast<float>(i - startIdx) * rowH;
            bool isHov = (crmCalPickerTarget == 0 && mPos.x >= startX + 4.f && mPos.x <= startX + contentW - 4.f && mPos.y >= ry && mPos.y < ry + rowH);
            bool isSel = (crmSelectedHistIdx == realIdx && crmShowDetailModal);

            if (isSel || isHov) {
                sf::RectangleShape rowHi(sf::Vector2f(contentW - 4.f, rowH - 1.f));
                rowHi.setPosition(startX + 2.f, ry);
                rowHi.setFillColor(isSel ? sf::Color(240, 249, 255) : sf::Color(248, 250, 252));
                window.draw(rowHi);
            }

            sf::RectangleShape rLine(sf::Vector2f(contentW - 40.f, 1.f));
            rLine.setPosition(startX + 20.f, ry + rowH - 1.f);
            rLine.setFillColor(sf::Color(241, 245, 249));
            window.draw(rLine);

            float midY = ry + rowH * 0.5f;

            drawTxt(r.maGiaoDich, col0X, midY - 10.f, 14, sf::Color(2, 132, 199), true);
            // Customer name only (removed duplicate "(U03)" aliasTag)
            drawTxt(r.hoTen, col1X, midY - 10.f, 14, sf::Color(15, 23, 42), true);
            drawTxt(r.soDienThoai.empty() ? "—" : r.soDienThoai, col2X, midY - 10.f, 14, sf::Color(51, 65, 85));

            bool isRedeem = (r.loaiGiaoDich == "DoiDiem");
            sf::Color pFill = isRedeem ? sf::Color(255, 241, 242) : sf::Color(220, 252, 231);
            sf::Color pTxt  = isRedeem ? sf::Color(190, 18, 60)   : sf::Color(4, 120, 87);
            std::string pLabel = isRedeem ? "- Đổi điểm" : "+ Tích điểm";

            RoundedRectRenderer::render(window, sf::Vector2f(col3X, midY - 14.f), sf::Vector2f(116.f, 28.f), 14.f, pFill);
            drawCenteredTxt(pLabel, col3X + 58.f, midY, 13, pTxt, true);

            std::string ptsStr = (isRedeem ? "-" : "+") + formatDotNumber(r.soDiem) + " điểm";
            drawRightTxt(ptsStr, col4Right, midY - 10.f, 14, pTxt, true);

            float maxNdW = (col6Right - 160.f) - col5X;
            sf::Text ndTxt(toSfString(r.noiDung), Theme::FontPrimary, Theme::scaleFont(14));
            ndTxt.setFillColor(sf::Color(30, 41, 59));
            sf::String fitNd = toSfString(r.noiDung);
            if (ndTxt.getLocalBounds().width > maxNdW) {
                while (fitNd.getSize() > 1) {
                    fitNd.erase(fitNd.getSize() - 1, 1);
                    ndTxt.setString(fitNd + sf::String("..."));
                    if (ndTxt.getLocalBounds().width <= maxNdW) break;
                }
            }
            ndTxt.setPosition(std::round(col5X), std::round(midY - 10.f));
            window.draw(ndTxt);

            std::string dispTime = r.thoiGian;
            if (dispTime.size() > 16) dispTime = dispTime.substr(0, 16);
            drawRightTxt(dispTime, col6Right, midY - 10.f, 14, sf::Color(71, 85, 105));
        }

        sf::RectangleShape footLine(sf::Vector2f(contentW - 40.f, 1.f));
        footLine.setPosition(startX + 20.f, 892.f);
        footLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(footLine);

        drawTxt("Trang " + std::to_string(crmCurrentPage + 1) + " / " + std::to_string(totalPages) +
                "  •  Tổng " + formatDotNumber(static_cast<long long>(filteredHistIndices.size())) + " giao dịch",
                startX + 20.f, 908.f, 14, sf::Color(100, 116, 139));
        if (totalPages > 1) {
            if (btnCrmPrevPage) btnCrmPrevPage->draw(window);
            if (btnCrmNextPage) btnCrmNextPage->draw(window);
        }

        // Interactive Calendar Date Picker Popup (rendered on top of table)
        if (crmCalPickerTarget == 1 || crmCalPickerTarget == 2) {
            float popW = 292.f;
            float popH = 304.f;
            float popX = (crmCalPickerTarget == 1) ? (startX + 682.f) : (startX + 912.f);
            if (popX + popW > 1676.f) popX = 1676.f - popW;
            float popY = 346.f;

            RoundedRectRenderer::render(window, sf::Vector2f(popX, popY), sf::Vector2f(popW, popH), 12.f, sf::Color::White, 1.5f, sf::Color(148, 163, 184));

            // Header: <  Tháng MM / YYYY  >
            RoundedRectRenderer::render(window, sf::Vector2f(popX + 12.f, popY + 12.f), sf::Vector2f(30.f, 28.f), 6.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
            drawCenteredTxt("<", popX + 27.f, popY + 26.f, 14, sf::Color(51, 65, 85), true);

            std::string monthHdr = "Tháng " + std::to_string(crmCalViewMonth) + " / " + std::to_string(crmCalViewYear);
            drawCenteredTxt(monthHdr, popX + popW * 0.5f, popY + 26.f, 14, sf::Color(15, 23, 42), true);

            RoundedRectRenderer::render(window, sf::Vector2f(popX + popW - 42.f, popY + 12.f), sf::Vector2f(30.f, 28.f), 6.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
            drawCenteredTxt(">", popX + popW - 27.f, popY + 26.f, 14, sf::Color(51, 65, 85), true);

            // Day of week header
            const char* dowLabels[7] = {"T2", "T3", "T4", "T5", "T6", "T7", "CN"};
            float gridX = popX + 12.f;
            float cellW = 38.f;
            for (int c = 0; c < 7; ++c) {
                drawCenteredTxt(dowLabels[c], gridX + static_cast<float>(c) * cellW + cellW * 0.5f, popY + 58.f, 12, sf::Color(100, 116, 139), true);
            }

            // Compute days grid
            std::tm firstDay{};
            firstDay.tm_year = crmCalViewYear - 1900;
            firstDay.tm_mon = crmCalViewMonth - 1;
            firstDay.tm_mday = 1;
            firstDay.tm_hour = 12;
            std::mktime(&firstDay);
            int mondayOffset = (firstDay.tm_wday + 6) % 7;
            int totalDays = crmDaysInMonth(crmCalViewMonth, crmCalViewYear);

            int td = 1, tmM = 1, ty = 2026;
            crmGetLocalToday(td, tmM, ty);
            int selD = 0, selM = 0, selY = 0;
            std::string curVal = (crmCalPickerTarget == 1 && crmFromDateInput) ? crmFromDateInput->getText()
                               : (crmCalPickerTarget == 2 && crmToDateInput) ? crmToDateInput->getText() : "";
            crmParseStrictDMY(curVal, selD, selM, selY);

            float gridY = popY + 78.f;
            float cellH = 30.f;
            for (int d = 1; d <= totalDays; ++d) {
                int slot = mondayOffset + (d - 1);
                int row = slot / 7;
                int col = slot % 7;
                float cx = gridX + static_cast<float>(col) * cellW;
                float cy = gridY + static_cast<float>(row) * cellH;

                bool isSelDay = (d == selD && crmCalViewMonth == selM && crmCalViewYear == selY);
                bool isToday = (d == td && crmCalViewMonth == tmM && crmCalViewYear == ty);
                bool isHoverDay = (mPos.x >= cx && mPos.x <= cx + cellW && mPos.y >= cy && mPos.y <= cy + cellH);

                if (isSelDay) {
                    RoundedRectRenderer::render(window, sf::Vector2f(cx + 3.f, cy + 2.f), sf::Vector2f(cellW - 6.f, cellH - 4.f), 6.f, sf::Color(2, 132, 199));
                } else if (isToday) {
                    RoundedRectRenderer::render(window, sf::Vector2f(cx + 3.f, cy + 2.f), sf::Vector2f(cellW - 6.f, cellH - 4.f), 6.f, sf::Color(240, 249, 255), 1.f, sf::Color(2, 132, 199));
                } else if (isHoverDay) {
                    RoundedRectRenderer::render(window, sf::Vector2f(cx + 3.f, cy + 2.f), sf::Vector2f(cellW - 6.f, cellH - 4.f), 6.f, sf::Color(241, 245, 249));
                }
                drawCenteredTxt(std::to_string(d), cx + cellW * 0.5f, cy + cellH * 0.5f, 13,
                    isSelDay ? sf::Color::White : (isToday ? sf::Color(2, 132, 199) : sf::Color(15, 23, 42)), isSelDay || isToday);
            }

            // Footer: Hôm nay | Xóa | Đóng
            float fY = popY + popH - 38.f;
            RoundedRectRenderer::render(window, sf::Vector2f(popX + 12.f, fY), sf::Vector2f(82.f, 28.f), 6.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
            drawCenteredTxt("Hôm nay", popX + 53.f, fY + 14.f, 12, sf::Color(2, 132, 199), true);

            RoundedRectRenderer::render(window, sf::Vector2f(popX + 102.f, fY), sf::Vector2f(60.f, 28.f), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
            drawCenteredTxt("Xóa", popX + 132.f, fY + 14.f, 12, sf::Color(71, 85, 105), true);

            RoundedRectRenderer::render(window, sf::Vector2f(popX + popW - 76.f, fY), sf::Vector2f(64.f, 28.f), 6.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
            drawCenteredTxt("Đóng", popX + popW - 44.f, fY + 14.f, 12, sf::Color(51, 65, 85), true);
        }
    } else {
        // ==========================================
        // SUB-TAB 0: QUẢN LÝ KHÁCH HÀNG (Auto-filter with debounced search, ~20% larger typography)
        // ==========================================
        std::string q = crmCustAppliedQuery;
        std::transform(q.begin(), q.end(), q.begin(), ::tolower);
        int filterIdx = crmTierDropdown ? crmTierDropdown->getSelectedIndex() : 0;

        std::vector<Customer> filteredCust;
        for (const auto& c : customerList) {
            std::string h = c.getHangThanhVien();
            if (filterIdx == 1 && (h != "Thuong" && h != "Standard" && !h.empty())) continue;
            if (filterIdx == 2 && (h != "ThanThiet" && h != "VIP" && h != "Bac")) continue;

            if (!q.empty()) {
                std::string hay = c.getMaKH() + " " + c.getHoTen() + " " + c.getSoDienThoai() + " " + c.getEmail();
                std::transform(hay.begin(), hay.end(), hay.begin(), ::tolower);
                if (hay.find(q) == std::string::npos) continue;
            }
            filteredCust.push_back(c);
        }

        drawTxt("DANH SÁCH HỒ SƠ KHÁCH HÀNG THÀNH VIÊN", startX + 20.f, tableCardY + 14.f, 16, sf::Color(15, 23, 42), true);

        float thY = tableCardY + 46.f;
        float thH = 44.f;
        sf::RectangleShape thBg(sf::Vector2f(contentW - 2.f, thH));
        thBg.setPosition(startX + 1.f, thY);
        thBg.setFillColor(sf::Color(248, 250, 252));
        window.draw(thBg);

        sf::RectangleShape thTop(sf::Vector2f(contentW - 2.f, 1.f));
        thTop.setPosition(startX + 1.f, thY);
        thTop.setFillColor(sf::Color(226, 232, 240));
        window.draw(thTop);

        sf::RectangleShape thBot(sf::Vector2f(contentW - 2.f, 1.f));
        thBot.setPosition(startX + 1.f, thY + thH);
        thBot.setFillColor(sf::Color(226, 232, 240));
        window.draw(thBot);

        drawTxt("MÃ KH", startX + 24.f, thY + 13.f, 14, sf::Color(71, 85, 105), true);
        drawTxt("HỌ VÀ TÊN", startX + 128.f, thY + 13.f, 14, sf::Color(71, 85, 105), true);
        drawTxt("SỐ ĐIỆN THOẠI", startX + 382.f, thY + 13.f, 14, sf::Color(71, 85, 105), true);
        drawTxt("EMAIL", startX + 556.f, thY + 13.f, 14, sf::Color(71, 85, 105), true);
        drawCenteredTxt("HẠNG THẺ", startX + 872.f, thY + 22.f, 14, sf::Color(71, 85, 105), true);
        drawRightTxt("ĐIỂM HIỆN CÓ", startX + 1126.f, thY + 13.f, 14, sf::Color(71, 85, 105), true);
        drawRightTxt("TỔNG CHI TIÊU", startX + contentW - 24.f, thY + 13.f, 14, sf::Color(71, 85, 105), true);

        int rowsPerPage = 8;
        int totalPages = std::max(1, static_cast<int>((filteredCust.size() + rowsPerPage - 1) / rowsPerPage));
        if (crmCurrentPage >= totalPages) crmCurrentPage = totalPages - 1;
        if (crmCurrentPage < 0) crmCurrentPage = 0;

        int startIdx = crmCurrentPage * rowsPerPage;
        int endIdx = std::min(startIdx + rowsPerPage, static_cast<int>(filteredCust.size()));

        float rowStartY = thY + thH;
        float rowH = 54.f;

        if (filteredCust.empty()) {
            drawCenteredTxt("Không tìm thấy khách hàng nào phù hợp.", startX + contentW * 0.5f, rowStartY + 150.f, 16, sf::Color(100, 116, 139));
        }

        for (int i = startIdx; i < endIdx; ++i) {
            const auto& c = filteredCust[i];
            float ry = rowStartY + static_cast<float>(i - startIdx) * rowH;
            float midY = ry + rowH * 0.5f;

            sf::RectangleShape rLine(sf::Vector2f(contentW - 40.f, 1.f));
            rLine.setPosition(startX + 20.f, ry + rowH - 1.f);
            rLine.setFillColor(sf::Color(241, 245, 249));
            window.draw(rLine);

            drawTxt(c.getMaKH(), startX + 24.f, midY - 10.f, 15, sf::Color(2, 132, 199), true);
            drawTxt(c.getHoTen(), startX + 128.f, midY - 10.f, 15, sf::Color(15, 23, 42), true);
            drawTxt(c.getSoDienThoai(), startX + 382.f, midY - 10.f, 15, sf::Color(51, 65, 85));
            drawTxt(c.getEmail().empty() ? "—" : c.getEmail(), startX + 556.f, midY - 10.f, 15, sf::Color(100, 116, 139));

            std::string h = c.getHangThanhVien();
            std::string hLabel = "Hạng Thường";
            sf::Color hBg = sf::Color(241, 245, 249);
            sf::Color hFg = sf::Color(71, 85, 105);
            if (h == "VIP") {
                hLabel = "VIP StarMember";
                hBg = sf::Color(254, 243, 199);
                hFg = sf::Color(180, 83, 9);
            } else if (h == "ThanThiet") {
                hLabel = "Thân Thiết";
                hBg = sf::Color(224, 242, 254);
                hFg = sf::Color(2, 132, 199);
            }
            RoundedRectRenderer::render(window, sf::Vector2f(startX + 802.f, midY - 15.f), sf::Vector2f(140.f, 30.f), 15.f, hBg);
            drawCenteredTxt(hLabel, startX + 872.f, midY, 13, hFg, true);

            drawRightTxt(formatDotNumber(c.getDiemTichLuy()) + " điểm", startX + 1126.f, midY - 10.f, 15, sf::Color(5, 150, 105), true);
            drawRightTxt(formatVndCurrency(c.getTongChiTieu()), startX + contentW - 24.f, midY - 10.f, 15, sf::Color(15, 23, 42), true);
        }

        sf::RectangleShape footLine(sf::Vector2f(contentW - 40.f, 1.f));
        footLine.setPosition(startX + 20.f, 892.f);
        footLine.setFillColor(sf::Color(226, 232, 240));
        window.draw(footLine);

        drawTxt("Trang " + std::to_string(crmCurrentPage + 1) + " / " + std::to_string(totalPages) +
                "  •  Tổng " + formatDotNumber(static_cast<long long>(filteredCust.size())) + " hội viên",
                startX + 20.f, 908.f, 14, sf::Color(100, 116, 139));
        if (totalPages > 1) {
            if (btnCrmPrevPage) btnCrmPrevPage->draw(window);
            if (btnCrmNextPage) btnCrmNextPage->draw(window);
        }
    }

    // ==========================================
    // 6.5 READ-ONLY MEMBER & INVOICE SUMMARY MODAL (when clicking a history row)
    // ==========================================
    if (crmShowDetailModal && crmSelectedHistIdx >= 0 && crmSelectedHistIdx < static_cast<int>(crmPointHistoryList.size())) {
        const auto& rec = crmPointHistoryList[crmSelectedHistIdx];
        sf::RectangleShape modalBack(sf::Vector2f(1728.f, 972.f));
        modalBack.setFillColor(sf::Color(15, 23, 42, 145));
        window.draw(modalBack);

        float dmW = 580.f;
        float dmH = 440.f;
        float dmX = (1728.f - dmW) * 0.5f;
        float dmY = (972.f - dmH) * 0.5f;

        RoundedRectRenderer::render(window, sf::Vector2f(dmX, dmY), sf::Vector2f(dmW, dmH), 14.f, sf::Color::White, 1.f, sf::Color(203, 213, 225));
        drawTxt("TÓM TẮT HỘI VIÊN & GIAO DỊCH ĐIỂM", dmX + 24.f, dmY + 18.f, 15, sf::Color(15, 23, 42), true);
        RoundedRectRenderer::render(window, sf::Vector2f(dmX + dmW - 50.f, dmY + 14.f), sf::Vector2f(30.f, 30.f), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
        drawCenteredTxt("×", dmX + dmW - 35.f, dmY + 29.f, 15, sf::Color(71, 85, 105), true);

        sf::RectangleShape hDiv(sf::Vector2f(dmW - 48.f, 1.f));
        hDiv.setPosition(dmX + 24.f, dmY + 56.f);
        hDiv.setFillColor(sf::Color(226, 232, 240));
        window.draw(hDiv);

        // Look up member profile + latest visit
        std::string tierStr = "Thường";
        int availPts = 0;
        long long totalSpent = 0;
        for (const auto& c : customerList) {
            if (c.getMaKH() == rec.maKhachHang) {
                tierStr = c.getHangThanhVien().empty() ? "Thường" : c.getHangThanhVien();
                availPts = c.getDiemTichLuy();
                totalSpent = c.getTongChiTieu();
                break;
            }
        }
        std::string latestVisit = rec.thoiGian;
        int bestKey = DateFormat::dateKey(rec.thoiGian.substr(0, std::min<size_t>(10, rec.thoiGian.size())));
        for (const auto& hItem : crmPointHistoryList) {
            if (hItem.maKhachHang == rec.maKhachHang && !hItem.thoiGian.empty()) {
                int k = DateFormat::dateKey(hItem.thoiGian.substr(0, std::min<size_t>(10, hItem.thoiGian.size())));
                if (k > bestKey) { bestKey = k; latestVisit = hItem.thoiGian; }
            }
        }

        // Member Summary Box
        RoundedRectRenderer::render(window, sf::Vector2f(dmX + 24.f, dmY + 68.f), sf::Vector2f(dmW - 48.f, 128.f), 10.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
        drawTxt(rec.hoTen + " (" + rec.maKhachHang + ")", dmX + 38.f, dmY + 78.f, 14, sf::Color(15, 23, 42), true);
        drawRightTxt("Hạng: " + tierStr, dmX + dmW - 38.f, dmY + 80.f, 12, sf::Color(2, 132, 199), true);
        drawTxt("Số điện thoại: " + (rec.soDienThoai.empty() ? "—" : rec.soDienThoai), dmX + 38.f, dmY + 106.f, 12, sf::Color(51, 65, 85));
        drawRightTxt("Điểm khả dụng: " + formatDotNumber(availPts) + " điểm", dmX + dmW - 38.f, dmY + 106.f, 12, sf::Color(5, 150, 105), true);
        drawTxt("Tổng chi tiêu: " + formatVndCurrency(totalSpent), dmX + 38.f, dmY + 132.f, 12, sf::Color(51, 65, 85));
        drawRightTxt("Lần ghé gần nhất: " + latestVisit, dmX + dmW - 38.f, dmY + 132.f, 12, sf::Color(71, 85, 105));
        drawTxt("Quy tắc: 1 điểm = 100 VNĐ • 10.000 VNĐ = +1 điểm • Điểm không hết hạn", dmX + 38.f, dmY + 162.f, 11, sf::Color(100, 116, 139));

        // Transaction & Linked Invoice Detail Box
        bool isRed = (rec.loaiGiaoDich == "DoiDiem");
        drawTxt("CHI TIẾT GIAO DỊCH " + rec.maGiaoDich, dmX + 24.f, dmY + 212.f, 12, sf::Color(71, 85, 105), true);
        drawTxt("Loại: " + std::string(isRed ? "Đổi điểm" : "Tích điểm") + " (" + (isRed ? "-" : "+") + formatDotNumber(rec.soDiem) + " điểm)", dmX + 24.f, dmY + 236.f, 13, isRed ? sf::Color(190, 18, 60) : sf::Color(4, 120, 87), true);
        drawRightTxt(rec.thoiGian, dmX + dmW - 24.f, dmY + 236.f, 12, sf::Color(100, 116, 139));
        drawTxt("Nội dung: " + rec.noiDung, dmX + 24.f, dmY + 262.f, 12, sf::Color(30, 41, 59));

        // Try to match invoice ID from content (e.g. INV-... or HD...)
        std::string matchedInvInfo = "";
        for (const auto& inv : invoiceList) {
            if (!inv.getMaHoaDon().empty() && rec.noiDung.find(inv.getMaHoaDon()) != std::string::npos) {
                matchedInvInfo = "Hóa đơn " + inv.getMaHoaDon() + "  •  " + formatVndCurrency(static_cast<long long>(std::round(inv.getTongTien()))) +
                                 "  •  " + inv.getHinhThucThanhToan() + "  •  " + inv.getTrangThaiThanhToan();
                break;
            }
        }
        RoundedRectRenderer::render(window, sf::Vector2f(dmX + 24.f, dmY + 294.f), sf::Vector2f(dmW - 48.f, 54.f), 8.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
        if (!matchedInvInfo.empty()) {
            drawTxt("Hóa đơn liên kết:", dmX + 36.f, dmY + 302.f, 11, sf::Color(2, 132, 199), true);
            drawTxt(matchedInvInfo, dmX + 36.f, dmY + 322.f, 12, sf::Color(15, 23, 42), true);
        } else {
            drawTxt("Lưu ý nghiệp vụ:", dmX + 36.f, dmY + 302.f, 11, sf::Color(2, 132, 199), true);
            drawTxt("Nhân viên chỉ xem đối soát; điều chỉnh điểm thực hiện theo quy trình duyệt Admin.", dmX + 36.f, dmY + 322.f, 11, sf::Color(71, 85, 105));
        }

        // Close button
        RoundedRectRenderer::render(window, sf::Vector2f(dmX + dmW - 124.f, dmY + dmH - 52.f), sf::Vector2f(100.f, 36.f), 8.f, sf::Color(2, 132, 199));
        drawCenteredTxt("Đóng", dmX + dmW - 74.f, dmY + dmH - 34.f, 12, sf::Color::White, true);
    }

    // ==========================================
    // 7. MODAL DIALOG FOR ADDING NEW MEMBER (Admin only)
    // ==========================================
    if (currentUserRole == "Admin" && showCrmAddModal) {
        sf::RectangleShape modalBack(sf::Vector2f(1728.f, 972.f));
        modalBack.setFillColor(sf::Color(15, 23, 42, 160));
        window.draw(modalBack);

        float modalW = 500.f;
        float modalH = 430.f;
        float modalX = (1728.f - modalW) / 2.f;
        float modalY = (972.f - modalH) / 2.f;

        RoundedRectRenderer::render(window, sf::Vector2f(modalX, modalY), sf::Vector2f(modalW, modalH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

        drawTxt("THÊM HỘI VIÊN MỚI (CINESTAR NEXUS)", modalX + 30.f, modalY + 24.f, 16, sf::Color(15, 23, 42), true);
        drawTxt("Đăng ký thẻ thành viên để tích điểm vé & F&B và tự động nâng hạng", modalX + 30.f, modalY + 50.f, 11.5, sf::Color(100, 116, 139));

        drawTxt("Họ và Tên hội viên *", modalX + 30.f, modalY + 84.f, 12, sf::Color(30, 41, 59), true);
        drawTxt("Số điện thoại di động *", modalX + 30.f, modalY + 154.f, 12, sf::Color(30, 41, 59), true);
        drawTxt("Địa chỉ Email", modalX + 30.f, modalY + 224.f, 12, sf::Color(30, 41, 59), true);

        if (inputCrmName) inputCrmName->draw(window);
        if (inputCrmPhone) inputCrmPhone->draw(window);
        if (inputCrmEmail) inputCrmEmail->draw(window);

        if (btnCrmCancel) btnCrmCancel->draw(window);
        if (btnCrmSave) btnCrmSave->draw(window);
    }
}

} // namespace UI
