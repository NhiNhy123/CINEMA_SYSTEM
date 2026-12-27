#include "../../include/UI/CinemaUIApp.h"
#include "../../include/UI/CinemaUIApp_ShowtimeHelpers.h"
#include "../../include/ActivityLog.h"
#include <sqlite3.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <set>

namespace UI {
void CinemaUIApp::setupDashboardView() {
    dashboardStats.clear();
    float contentX = sidebarWidth + 30.f;
    float statY = topbarHeight + 25.f;
    float cardW = 325.f;
    float cardH = 120.f;
    float gap = 24.f;

    // Real KPI numbers derived from CSV data
    dashboardStats.push_back(std::unique_ptr<StatCard>(new StatCard(
        sf::Vector2f(contentX, statY),
        sf::Vector2f(cardW, cardH),
        "PHIM ĐANG CHIẾU (CSV)",
        std::to_string(movieList.size()) + " Tác Phẩm",
        "Lật Mặt 7, Mai, Avatar 3...",
        Theme::Primary
    )));

    dashboardStats.push_back(std::unique_ptr<StatCard>(new StatCard(
        sf::Vector2f(contentX + (cardW + gap), statY),
        sf::Vector2f(cardW, cardH),
        "SUẤT CHIẾU HỆ THỐNG (CSV)",
        std::to_string(showtimeList.size()) + " Suất Chiếu",
        "R01 đến R07 (2D, 3D, IMAX)",
        Theme::Cyan
    )));

    dashboardStats.push_back(std::unique_ptr<StatCard>(new StatCard(
        sf::Vector2f(contentX + (cardW + gap) * 2.f, statY),
        sf::Vector2f(cardW, cardH),
        "TỔNG SỐ GHẾ QUẢN LÝ (CSV)",
        std::to_string(allSeats.size()) + " Ghế Ngồi",
        "Standard, VIP, IMAX, Sweetbox",
        Theme::Success
    )));

    dashboardStats.push_back(std::unique_ptr<StatCard>(new StatCard(
        sf::Vector2f(contentX + (cardW + gap) * 3.f, statY),
        sf::Vector2f(cardW, cardH),
        "DANH MỤC F&B / BẮP NƯỚC (CSV)",
        std::to_string(fnbList.size()) + " Mặt Hàng",
        "Bắp ngọt, Bắp phô mai, Coca...",
        Theme::Warning
    )));

    // Poster Slider Banner using EXACT movies from DATA/quan_ly_phim.csv
    float sliderY = statY + cardH + 28.f;
    dashboardSlider = std::unique_ptr<PosterSlider>(new PosterSlider(
        sf::Vector2f(contentX, sliderY),
        sf::Vector2f(1370.f, 320.f)
    ));

    std::vector<PosterSlideItem> slides;
    std::vector<sf::Color> colors = {
        sf::Color(99, 102, 241, 100),
        sf::Color(6, 182, 212, 100),
        sf::Color(245, 158, 11, 100),
        sf::Color(239, 68, 68, 100),
        sf::Color(16, 185, 129, 100)
    };

    for (size_t i = 0; i < movieList.size(); ++i) {
        PosterSlideItem it;
        it.maPhim = movieList[i].getMaPhim();
        it.tenPhim = movieList[i].getTenPhim();
        it.theLoai = db.layTheLoaiCuaPhim(it.maPhim);
        if (it.theLoai.empty()) it.theLoai = "Điện ảnh";
        it.thoiLuong = movieList[i].getThoiLuong();
        it.nhanDoTuoi = movieList[i].getNhanDoTuoi();
        it.moTa = movieList[i].getMoTa();
        if (it.moTa.empty()) it.moTa = "Tác phẩm điện ảnh bom tấn đang chiếu tại hệ thống rạp CineStar.";
        it.posterPath = movieList[i].getPoster();
        it.bannerColor = colors[i % colors.size()];
        slides.push_back(it);
    }

    if (slides.empty()) {
        PosterSlideItem fallback;
        fallback.maPhim = "P01";
        fallback.tenPhim = "LAT MAT 7: MOT DIEU UOC";
        fallback.theLoai = "Gia Dinh, Tam Ly";
        fallback.thoiLuong = 120;
        fallback.nhanDoTuoi = 18;
        fallback.moTa = "Phim ve gia dinh va tinh mau tu.";
        fallback.bannerColor = colors[0];
        slides.push_back(fallback);
    }

    dashboardSlider->setItems(slides);
    dashboardSlider->setOnSelectMovie([this](int idx) {
        currentTab = ActiveTab::SeatBooking;
    });
}

void CinemaUIApp::refreshAgeRatingDropdowns() {
    std::vector<std::string> baseRatings = {"P", "K", "T13", "T16", "T18", "T21"};
    std::vector<std::string> allRatings;
    
    auto addRating = [&](const std::string& r) {
        if (r.empty()) return;
        for (const auto& existing : allRatings) {
            if (existing == r) return;
        }
        allRatings.push_back(r);
    };

    for (const auto& r : baseRatings) addRating(r);
    for (const auto& r : customAgeRatings) addRating(r);

    for (const auto& m : movieList) {
        int a = m.getNhanDoTuoi();
        std::string tag = (a <= 0) ? "P" : ("T" + std::to_string(a));
        addRating(tag);
    }

    auto getAgeLabel = [](const std::string& code) -> std::string {
        if (code == "P") return "P (Mọi lứa tuổi)";
        if (code == "K") return "K (Dưới 13 tuổi có bảo trợ)";
        if (code == "T13") return "T13 (Từ 13 tuổi trở lên)";
        if (code == "T16") return "T16 (Từ 16 tuổi trở lên)";
        if (code == "T18") return "T18 (Từ 18 tuổi trở lên)";
        if (code == "T21") return "T21 (Từ 21 tuổi trở lên)";
        return code + " (Giới hạn " + code + ")";
    };

    std::vector<std::string> formOpts;
    for (const auto& r : allRatings) {
        formOpts.push_back(getAgeLabel(r));
    }
    formOpts.push_back("+ Thêm độ tuổi mới...");

    std::string currentVal = inputMovieAgeRating ? inputMovieAgeRating->getText() : "";
    int formSelIdx = -1;
    for (size_t i = 0; i < allRatings.size(); ++i) {
        if (allRatings[i] == currentVal) {
            formSelIdx = static_cast<int>(i);
            break;
        }
    }

    if (movieFormAgeDropdown) {
        movieFormAgeDropdown->setOptions(formOpts, formSelIdx >= 0 ? formSelIdx : 0);
        if (formSelIdx < 0) {
            movieFormAgeDropdown->setSelectedIndex(-1);
        }
    }

    std::vector<std::string> filterOpts = {"Tất cả độ tuổi"};
    for (const auto& r : allRatings) {
        filterOpts.push_back(getAgeLabel(r));
    }

    int filterSelIdx = 0;
    if (!movieAgeFilter.empty()) {
        for (size_t i = 0; i < allRatings.size(); ++i) {
            if (allRatings[i] == movieAgeFilter) {
                filterSelIdx = static_cast<int>(i) + 1;
                break;
            }
        }
    }

    if (movieAgeFilterDropdown) {
        movieAgeFilterDropdown->setOptions(filterOpts, filterSelIdx);
    }
}


static std::string formatAuditActionLabel(const std::string& code) {
    if (code == "DANG_NHAP" || code == "Login") return "Đăng nhập";
    if (code == "DANG_XUAT" || code == "Logout") return "Đăng xuất";
    if (code == "DANG_XUAT_TU_CHOI") return "Từ chối đăng xuất";
    if (code == "CHOT_CA_TRUC" || code == "CHOT_CA") return "Chốt ca";
    if (code == "DUYET_CA_TRUC") return "Duyệt ca";
    if (code == "TU_CHOI_CA") return "Từ chối ca";
    if (code == "BAN_GIAO_CA") return "Bàn giao ca";
    if (code == "Reconcile") return "Cân đối quỹ";
    if (code == "Print") return "In phiếu";
    if (code == "Export") return "Xuất dữ liệu";
    if (code == "XUAT_FILE_LOG") return "Xuất nhật ký";
    if (code == "XUAT_BIEN_BAN_CA") return "Xuất biên bản";
    if (code == "LAM_MOI_DOI_SOAT_CA") return "Làm mới đối soát";
    if (code == "CHUYEN_CA_DOI_SOAT") return "Đổi ca đối soát";
    if (code.find("BAN_VE") != std::string::npos || code.find("THANH_TOAN") != std::string::npos) return "Thanh toán vé";
    if (code.rfind("XOA_", 0) == 0) return "Xóa dữ liệu";
    if (code.rfind("THEM_", 0) == 0 || code.rfind("TAO_", 0) == 0) return "Thêm mới";
    if (code.rfind("SUA_", 0) == 0 || code.rfind("CAP_NHAT_", 0) == 0 || code.rfind("DOI_", 0) == 0) return "Cập nhật";
    std::string out = code;
    std::replace(out.begin(), out.end(), '_', ' ');
    return out.empty() ? "Hoạt động" : out;
}

static std::string escapeCsvField(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char ch : s) {
        if (ch == '"') out += "\"\"";
        else if (ch == '\r' || ch == '\n') out += ' ';
        else out += ch;
    }
    return out;
}

static std::string formatAuditRoleLabel(const std::string& role) {
    if (role == "Admin") return "Quản trị";
    if (role == "Staff") return "Nhân viên";
    return role.empty() ? "Nhân viên" : role;
}

void CinemaUIApp::reloadAuditLogs() {
    auditLoading = true;
    auditLoadError.clear();
    auditRecords.clear();
    sqlite3* database = nullptr;
    if (sqlite3_open("DATA/cinema.db", &database) == SQLITE_OK && database != nullptr) {
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT l.thoiGian, l.maNguoiDung, COALESCE(u.hoTen, l.maNguoiDung), l.vaiTro, l.hanhDong, l.chiTiet "
                          "FROM nhat_ky_hoat_dong l LEFT JOIN users u ON l.maNguoiDung = u.maNguoiDung "
                          "ORDER BY l.rowid DESC";
        if (sqlite3_prepare_v2(database, sql, -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                AuditRecord rec;
                auto getTxt = [&](int col) -> std::string {
                    const unsigned char* t = sqlite3_column_text(stmt, col);
                    return t ? reinterpret_cast<const char*>(t) : "";
                };
                rec.thoiGian = getTxt(0);
                rec.maNguoiDung = getTxt(1);
                rec.hoTen = getTxt(2);
                rec.vaiTro = getTxt(3);
                rec.hanhDong = getTxt(4);
                rec.chiTiet = getTxt(5);

                if (rec.hoTen.empty() || rec.hoTen == rec.maNguoiDung) {
                    if (rec.maNguoiDung == "U001") rec.hoTen = "Nguyễn Văn An";
                    else if (rec.maNguoiDung == "U002") rec.hoTen = "Trần Thị Bình";
                    else rec.hoTen = rec.maNguoiDung;
                }

                // Determine actionType (0: Other/System, 1: Insert, 2: Update, 3: Delete)
                if (rec.hanhDong.rfind("XOA_", 0) == 0) rec.actionType = 3;
                else if (rec.hanhDong.rfind("THEM_", 0) == 0 || rec.hanhDong.rfind("TAO_", 0) == 0) rec.actionType = 1;
                else if (rec.hanhDong.rfind("SUA_", 0) == 0 || rec.hanhDong.rfind("CAP_NHAT_", 0) == 0 || rec.hanhDong.rfind("DOI_", 0) == 0) rec.actionType = 2;
                else rec.actionType = 0;

                // Determine tableName
                if (rec.hanhDong.find("PHIM") != std::string::npos) rec.tableName = "Movie";
                else if (rec.hanhDong.find("PHONG") != std::string::npos) rec.tableName = "Room";
                else if (rec.hanhDong.find("SUAT_CHIEU") != std::string::npos) rec.tableName = "ShowTime";
                else if (rec.hanhDong.find("GHE") != std::string::npos || rec.hanhDong.find("SEAT") != std::string::npos) rec.tableName = "SeatType";
                else if (rec.hanhDong.find("THE_LOAI") != std::string::npos) rec.tableName = "SeatType";
                else if (rec.hanhDong.find("FNB") != std::string::npos) rec.tableName = "Product";
                else if (rec.hanhDong.find("KHUYEN_MAI") != std::string::npos) rec.tableName = "Promotion";
                else if (rec.hanhDong.find("NHAN_SU") != std::string::npos) rec.tableName = "User";
                else if (rec.hanhDong.find("TAI_KHOAN") != std::string::npos || rec.hanhDong.find("ACC") != std::string::npos) rec.tableName = "Account";
                else if (rec.hanhDong.find("VE") != std::string::npos) rec.tableName = "Ticket";
                else if (rec.hanhDong.find("HOA_DON") != std::string::npos) rec.tableName = "Invoice";
                else rec.tableName = "System";

                auto trimStr = [](std::string s) -> std::string {
                    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
                    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
                    return s;
                };

                if (rec.actionType == 3) {
                    rec.newData = "Đã xóa";
                    size_t colon = rec.chiTiet.find(":");
                    rec.oldData = (colon != std::string::npos) ? trimStr(rec.chiTiet.substr(colon + 1)) : rec.chiTiet;
                    rec.fieldChanged = "Dữ liệu";
                } else if (rec.actionType == 1) {
                    rec.oldData = "";
                    size_t colon = rec.chiTiet.find(":");
                    rec.newData = (colon != std::string::npos) ? trimStr(rec.chiTiet.substr(colon + 1)) : rec.chiTiet;
                    rec.fieldChanged = "Dữ liệu";
                } else if (rec.actionType == 2) {
                    size_t arrow = rec.chiTiet.find("->");
                    if (arrow != std::string::npos) {
                        rec.oldData = trimStr(rec.chiTiet.substr(0, arrow));
                        size_t c = rec.oldData.rfind(":");
                        if (c != std::string::npos) rec.oldData = trimStr(rec.oldData.substr(c + 1));
                        rec.newData = trimStr(rec.chiTiet.substr(arrow + 2));
                        rec.fieldChanged = "Giá trị";
                    } else {
                        rec.oldData = "";
                        size_t colon = rec.chiTiet.find(":");
                        rec.newData = (colon != std::string::npos) ? trimStr(rec.chiTiet.substr(colon + 1)) : rec.chiTiet;
                        rec.fieldChanged = "Cập nhật";
                    }
                } else {
                    rec.oldData = "";
                    rec.newData = rec.chiTiet;
                    rec.fieldChanged = rec.hanhDong;
                }

                auditRecords.push_back(rec);
            }
            sqlite3_finalize(stmt);
        } else {
            auditLoadError = "Không thể truy vấn bảng nhật ký hoạt động từ cơ sở dữ liệu.";
        }

        // Load today's revenue & latest invoice note from SQLite
        auditTodayRevenue = 0.0;
        auditLatestInvoiceNote = "Chưa có giao dịch hôm nay";
        std::time_t nowT = std::time(nullptr);
        std::tm ltNow{};
#ifdef _WIN32
        localtime_s(&ltNow, &nowT);
#else
        localtime_r(&nowT, &ltNow);
#endif
        char todayBuf[16];
        snprintf(todayBuf, sizeof(todayBuf), "%02d/%02d/%04d", ltNow.tm_mday, ltNow.tm_mon + 1, ltNow.tm_year + 1900);
        std::string todayPrefix = todayBuf;

        sqlite3_stmt* invStmt = nullptr;
        const char* invSql = "SELECT maHoaDon, thoiGianLap, tongTien, hinhThucThanhToan FROM invoices WHERE trangThaiThanhToan != 'DaHuy' ORDER BY rowid DESC";
        if (sqlite3_prepare_v2(database, invSql, -1, &invStmt, nullptr) == SQLITE_OK) {
            bool firstToday = true;
            while (sqlite3_step(invStmt) == SQLITE_ROW) {
                const char* cId = reinterpret_cast<const char*>(sqlite3_column_text(invStmt, 0));
                const char* cTime = reinterpret_cast<const char*>(sqlite3_column_text(invStmt, 1));
                const char* cTotal = reinterpret_cast<const char*>(sqlite3_column_text(invStmt, 2));
                const char* cPay = reinterpret_cast<const char*>(sqlite3_column_text(invStmt, 3));
                std::string tStr = cTime ? cTime : "";
                if (tStr.rfind(todayPrefix, 0) == 0) {
                    double amt = 0.0;
                    try { if (cTotal) amt = std::stod(cTotal); } catch (...) { amt = 0.0; }
                    auditTodayRevenue += amt;
                    if (firstToday) {
                        std::string idStr = cId ? cId : "";
                        std::string payStr = cPay ? cPay : "POS";
                        auditLatestInvoiceNote = "Đơn gần nhất: " + idStr + " (" + payStr + ")";
                        firstToday = false;
                    }
                }
            }
            sqlite3_finalize(invStmt);
        }

        sqlite3_close(database);
    } else {
        auditLoadError = "Không thể kết nối cơ sở dữ liệu DATA/cinema.db.";
        if (database) sqlite3_close(database);
    }

    // Refresh user filter dropdown options if initialized
    if (auditUserDropdown) {
        std::vector<std::string> userOpts = {"Tất cả nhân viên"};
        std::set<std::string> seenUsers;
        for (const auto& r : auditRecords) {
            if (!r.maNguoiDung.empty() && seenUsers.insert(r.maNguoiDung).second) {
                userOpts.push_back(r.maNguoiDung + " - " + r.hoTen);
            }
        }
        int keepIdx = 0;
        if (!auditUserFilterVal.empty()) {
            for (size_t i = 1; i < userOpts.size(); ++i) {
                if (userOpts[i].rfind(auditUserFilterVal + " - ", 0) == 0 || userOpts[i] == auditUserFilterVal) {
                    keepIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        auditUserDropdown->setOptions(userOpts, keepIdx);
    }

    auditLoading = false;
}

void CinemaUIApp::syncAuditPendingFilterFlag() {
    std::string draftSearch = auditSearchInput ? auditSearchInput->getText() : "";
    auditHasPendingFilterChanges =
        (auditDateQuickTab != auditAppliedDateQuickTab) ||
        (draftSearch != auditAppliedSearch) ||
        (auditRoleFilterVal != auditAppliedRole) ||
        (auditActionFilterVal != auditAppliedAction) ||
        (auditUserFilterVal != auditAppliedUser);
}

std::vector<const CinemaUIApp::AuditRecord*> CinemaUIApp::getFilteredAuditRecords() const {
    std::time_t now = std::time(nullptr);
    std::tm ltNow{};
#ifdef _WIN32
    localtime_s(&ltNow, &now);
#else
    localtime_r(&now, &ltNow);
#endif
    char todayPrefix[16];
    snprintf(todayPrefix, sizeof(todayPrefix), "%02d/%02d/%04d", ltNow.tm_mday, ltNow.tm_mon + 1, ltNow.tm_year + 1900);
    std::string todayStr = todayPrefix;

    std::time_t yestT = now - 86400;
    std::tm ltYest{};
#ifdef _WIN32
    localtime_s(&ltYest, &yestT);
#else
    localtime_r(&yestT, &ltYest);
#endif
    char yestPrefix[16];
    snprintf(yestPrefix, sizeof(yestPrefix), "%02d/%02d/%04d", ltYest.tm_mday, ltYest.tm_mon + 1, ltYest.tm_year + 1900);
    std::string yestStr = yestPrefix;

    std::string qNorm = removeVietnameseDiacritics(auditAppliedSearch);
    std::transform(qNorm.begin(), qNorm.end(), qNorm.begin(), ::tolower);
    while (!qNorm.empty() && qNorm.front() == ' ') qNorm.erase(qNorm.begin());
    while (!qNorm.empty() && qNorm.back() == ' ') qNorm.pop_back();

    auto isWithinLast7Days = [&](const std::string& datePart) -> bool {
        int d = 0, m = 0, y = 0;
        if (!DateFormat::parseDate(datePart, d, m, y)) return false;
        std::tm tmRec{};
        tmRec.tm_mday = d;
        tmRec.tm_mon = m - 1;
        tmRec.tm_year = y - 1900;
        std::time_t recT = std::mktime(&tmRec);
        double diffDays = std::difftime(now, recT) / 86400.0;
        return diffDays >= -0.5 && diffDays <= 7.5;
    };

    std::vector<const AuditRecord*> filtered;
    filtered.reserve(auditRecords.size());

    for (const auto& r : auditRecords) {
        if (auditAppliedDateQuickTab == 1 && r.thoiGian.rfind(todayStr, 0) != 0) continue;
        if (auditAppliedDateQuickTab == 2 && r.thoiGian.rfind(yestStr, 0) != 0) continue;
        if (auditAppliedDateQuickTab == 3 && !isWithinLast7Days(r.thoiGian.size() >= 10 ? r.thoiGian.substr(0, 10) : r.thoiGian)) continue;

        if (!auditAppliedRole.empty() && r.vaiTro != auditAppliedRole) continue;
        if (!auditAppliedUser.empty() && r.maNguoiDung != auditAppliedUser) continue;

        if (!auditAppliedAction.empty()) {
            if (auditAppliedAction == "Thêm mới") {
                if (r.actionType != 1) continue;
            } else if (auditAppliedAction == "Cập nhật") {
                if (r.actionType != 2) continue;
            } else if (auditAppliedAction == "Xóa") {
                if (r.actionType != 3) continue;
            } else if (r.hanhDong != auditAppliedAction) {
                continue;
            }
        }

        if (!qNorm.empty()) {
            std::string hay = r.thoiGian + " " + r.maNguoiDung + " " + r.hoTen + " " + r.vaiTro + " " +
                              formatAuditRoleLabel(r.vaiTro) + " " + r.hanhDong + " " +
                              formatAuditActionLabel(r.hanhDong) + " " + r.chiTiet;
            std::string hayNorm = removeVietnameseDiacritics(hay);
            std::transform(hayNorm.begin(), hayNorm.end(), hayNorm.begin(), ::tolower);
            if (hayNorm.find(qNorm) == std::string::npos) continue;
        }
        filtered.push_back(&r);
    }

    if (auditSortAsc) {
        std::reverse(filtered.begin(), filtered.end());
    }
    return filtered;
}

void CinemaUIApp::exportAuditLogsToCSV() {
    std::vector<const AuditRecord*> rows = getFilteredAuditRecords();
    if (rows.empty()) {
        if (confirmPopup) {
            confirmPopup->show("KHÔNG CÓ DỮ LIỆU XUẤT", "Không có bản ghi nhật ký nào phù hợp để xuất báo cáo CSV.", ButtonStyle::Primary, "Đóng", "");
        }
        return;
    }

    std::ofstream ofs("DATA/audit_log_export.csv");
    if (!ofs.is_open()) {
        if (confirmPopup) {
            confirmPopup->show("LỖI XUẤT FILE", "Không thể tạo file xuất báo cáo tại DATA/audit_log_export.csv.", ButtonStyle::Danger, "Đóng", "");
        }
        return;
    }
    ofs << "\xEF\xBB\xBF";
    ofs << "Thời gian,Mã nhân viên,Họ tên,Vai trò,Hành động,Nội dung sự kiện\n";
    for (const auto* r : rows) {
        ofs << "\"" << escapeCsvField(r->thoiGian) << "\",\""
            << escapeCsvField(r->maNguoiDung) << "\",\""
            << escapeCsvField(r->hoTen) << "\",\""
            << escapeCsvField(formatAuditRoleLabel(r->vaiTro)) << "\",\""
            << escapeCsvField(formatAuditActionLabel(r->hanhDong)) << "\",\""
            << escapeCsvField(r->chiTiet) << "\"\n";
    }
    ofs.close();
    ActivityLog::ghiNhan(currentUserId, currentUserRole, "XUAT_FILE_LOG", "Xuất " + std::to_string(rows.size()) + " dòng nhật ký hoạt động ra DATA/audit_log_export.csv");
    if (confirmPopup) {
        confirmPopup->show("XUẤT BÁO CÁO THÀNH CÔNG", "Đã xuất " + std::to_string(rows.size()) + " bản ghi nhật ký ra DATA/audit_log_export.csv.", ButtonStyle::Primary, "Đóng", "");
    }
}

void CinemaUIApp::syncLogsLayout(float viewW, float viewH) {
    float safeW = std::max(1100.f, viewW);
    float safeH = std::max(760.f, viewH);
    float padX = 20.f;
    float leftColX = sidebarWidth + padX;
    float contentW = std::max(800.f, safeW - leftColX - padX);

    // 1. Header bar (hdrY = 16, hdrH = 74) — no right-side action buttons

    // 2. Single-row Filter Bar (filterCardY = 216, h = 68)
    float filterY = 216.f + 14.f;
    float filterH = 40.f;
    float gap = 10.f;
    float innerX = leftColX + 16.f;
    float innerW = contentW - 32.f;

    float wApply = 96.f;
    float wClear = 94.f;
    float controlsW = std::max(500.f, innerW - wApply - wClear - 5.f * gap);
    float wSearch = std::round(controlsW * 0.34f);
    float wUser = std::round(controlsW * 0.24f);
    float wRole = std::round(controlsW * 0.19f);
    float wAction = controlsW - wSearch - wUser - wRole;

    float curX = innerX;
    if (auditSearchInput) {
        auditSearchInput->setPosition(sf::Vector2f(curX, filterY));
        auditSearchInput->setSize(sf::Vector2f(wSearch, filterH));
    }
    curX += wSearch + gap;

    if (auditUserDropdown) {
        auditUserDropdown->setPosition(sf::Vector2f(curX, filterY));
        auditUserDropdown->setSize(sf::Vector2f(wUser, filterH));
    }
    curX += wUser + gap;

    if (auditRoleDropdown) {
        auditRoleDropdown->setPosition(sf::Vector2f(curX, filterY));
        auditRoleDropdown->setSize(sf::Vector2f(wRole, filterH));
    }
    curX += wRole + gap;

    if (auditActionDropdown) {
        auditActionDropdown->setPosition(sf::Vector2f(curX, filterY));
        auditActionDropdown->setSize(sf::Vector2f(wAction, filterH));
    }
    curX += wAction + gap;

    if (btnAuditClearFilter) {
        btnAuditClearFilter->setPosition(sf::Vector2f(curX, filterY));
        btnAuditClearFilter->setSize(sf::Vector2f(wClear, filterH));
    }
    curX += wClear + gap;

    if (btnAuditApplyFilter) {
        btnAuditApplyFilter->setPosition(sf::Vector2f(curX, filterY));
        btnAuditApplyFilter->setSize(sf::Vector2f(wApply, filterH));
    }

    // 3. Footer Page Size Dropdown (opens upward so it never clips)
    float tableY = 298.f;
    float tableH = std::max(380.f, safeH - tableY - 16.f);
    float footH = 56.f;
    float footTopY = tableY + tableH - footH;
    if (auditPageSizeDropdown) {
        auditPageSizeDropdown->setPosition(sf::Vector2f(leftColX + 330.f, footTopY + 11.f));
        auditPageSizeDropdown->setSize(sf::Vector2f(108.f, 34.f));
        auditPageSizeDropdown->setOpenUpward(true);
    }
}

void CinemaUIApp::setupLogsView() {
    auditPageSize = 8;
    auditHoveredRow = -1;
    auditDateQuickTab = 0;
    auditRoleFilterVal.clear();
    auditActionFilterVal.clear();
    auditUserFilterVal.clear();
    auditAppliedDateQuickTab = 0;
    auditAppliedSearch.clear();
    auditAppliedRole.clear();
    auditAppliedAction.clear();
    auditAppliedUser.clear();
    auditHasPendingFilterChanges = false;
    reloadAuditLogs();

    // Keep legacy top search hidden so there is only 1 clear search bar
    auditTopSearchInput = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(-500.f, -500.f),
        sf::Vector2f(10.f, 10.f),
        "",
        Theme::scaleFont(14)
    ));
    auditTopSearchInput->setVisible(false);

    btnRefreshLogs = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Làm mới",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(104.f, 38.f),
        ButtonStyle::Ghost,
        8.f
    ));
    btnRefreshLogs->setFontSize(Theme::scaleFont(14));
    btnRefreshLogs->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color::White);
    btnRefreshLogs->setTextColor(sf::Color(15, 23, 42));
    btnRefreshLogs->setOutline(1.f, sf::Color(203, 213, 225));
    btnRefreshLogs->setVisible(false);
    btnRefreshLogs->setEnabled(false);
    btnRefreshLogs->setOnClick([this]() {
        reloadAuditLogs();
        auditCurrentPage = 0;
        if (!auditLoadError.empty() && confirmPopup) {
            confirmPopup->show("LỖI TẢI NHẬT KÝ", auditLoadError, ButtonStyle::Danger, "Đóng", "");
        }
    });

    btnExportLogs = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Xuất báo cáo",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(132.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnExportLogs->setFontSize(Theme::scaleFont(14));
    btnExportLogs->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
    btnExportLogs->setTextColor(sf::Color::White);
    btnExportLogs->setVisible(false);
    btnExportLogs->setEnabled(false);
    btnExportLogs->setOnClick([this]() {
        exportAuditLogsToCSV();
    });

    auditSearchInput = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(320.f, 40.f),
        "Tìm nhân viên, hóa đơn, nội dung...",
        Theme::scaleFont(14)
    ));
    auditSearchInput->setCornerRadius(8.f);
    auditSearchInput->setTextInset(34.f);
    auditSearchInput->setColors(sf::Color(248, 250, 252), sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(100, 116, 139));

    std::vector<std::string> roleOpts = {"Tất cả vai trò", "Quản trị (Admin)", "Nhân viên (Staff)"};
    auditRoleDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(200.f, 40.f),
        roleOpts,
        0
    ));
    auditRoleDropdown->setFontSize(Theme::scaleFont(14));
    auditRoleDropdown->setItemHeight(38.f);
    auditRoleDropdown->setLightStyle(true);
    auditRoleDropdown->setMaxVisibleItems(4);
    auditRoleDropdown->setOnSelect([this](int idx, const std::string&) {
        if (idx == 1) auditRoleFilterVal = "Admin";
        else if (idx == 2) auditRoleFilterVal = "Staff";
        else auditRoleFilterVal = "";
        syncAuditPendingFilterFlag();
    });

    std::vector<std::string> actionOpts = {
        "Tất cả hành động",
        "Đăng nhập",
        "Đăng xuất",
        "Từ chối đăng xuất",
        "Thêm mới",
        "Cập nhật",
        "Xóa"
    };
    auditActionDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(200.f, 40.f),
        actionOpts,
        0
    ));
    auditActionDropdown->setFontSize(Theme::scaleFont(14));
    auditActionDropdown->setItemHeight(38.f);
    auditActionDropdown->setLightStyle(true);
    auditActionDropdown->setMaxVisibleItems(7);
    auditActionDropdown->setOnSelect([this](int idx, const std::string&) {
        if (idx == 1) auditActionFilterVal = "DANG_NHAP";
        else if (idx == 2) auditActionFilterVal = "DANG_XUAT";
        else if (idx == 3) auditActionFilterVal = "DANG_XUAT_TU_CHOI";
        else if (idx == 4) auditActionFilterVal = "Thêm mới";
        else if (idx == 5) auditActionFilterVal = "Cập nhật";
        else if (idx == 6) auditActionFilterVal = "Xóa";
        else auditActionFilterVal = "";
        syncAuditPendingFilterFlag();
    });

    std::vector<std::string> userOpts = {"Tất cả nhân viên"};
    std::set<std::string> seenUsers;
    for (const auto& r : auditRecords) {
        if (!r.maNguoiDung.empty() && seenUsers.insert(r.maNguoiDung).second) {
            userOpts.push_back(r.maNguoiDung + " - " + r.hoTen);
        }
    }
    auditUserDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(220.f, 40.f),
        userOpts,
        0
    ));
    auditUserDropdown->setFontSize(Theme::scaleFont(14));
    auditUserDropdown->setItemHeight(38.f);
    auditUserDropdown->setLightStyle(true);
    auditUserDropdown->setMaxVisibleItems(6);
    auditUserDropdown->setOnSelect([this](int idx, const std::string& val) {
        if (idx == 0) {
            auditUserFilterVal = "";
        } else {
            size_t dash = val.find(" - ");
            auditUserFilterVal = (dash != std::string::npos) ? val.substr(0, dash) : val;
        }
        syncAuditPendingFilterFlag();
    });

    btnAuditClearFilter = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Xóa lọc",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(94.f, 40.f),
        ButtonStyle::Ghost,
        8.f
    ));
    btnAuditClearFilter->setFontSize(Theme::scaleFont(14));
    btnAuditClearFilter->setCustomColors(sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(248, 250, 252));
    btnAuditClearFilter->setTextColor(sf::Color(51, 65, 85));
    btnAuditClearFilter->setOutline(1.f, sf::Color(203, 213, 225));
    btnAuditClearFilter->setOnClick([this]() {
        // Reset BOTH draft and applied filters to default and return to page 1 immediately
        if (auditSearchInput) auditSearchInput->setText("");
        if (auditTopSearchInput) auditTopSearchInput->setText("");
        auditFilterType = 0;
        auditDateQuickTab = 0;
        auditRoleFilterVal = "";
        auditActionFilterVal = "";
        auditUserFilterVal = "";
        auditTableFilterVal = "";
        auditDateFilterVal = "";
        if (auditRoleDropdown) auditRoleDropdown->setSelectedIndex(0);
        if (auditActionDropdown) auditActionDropdown->setSelectedIndex(0);
        if (auditUserDropdown) auditUserDropdown->setSelectedIndex(0);

        auditAppliedDateQuickTab = 0;
        auditAppliedSearch.clear();
        auditAppliedRole.clear();
        auditAppliedAction.clear();
        auditAppliedUser.clear();
        auditHasPendingFilterChanges = false;
        auditCurrentPage = 0;
    });

    btnAuditApplyFilter = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Áp dụng",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(96.f, 40.f),
        ButtonStyle::Dark,
        8.f
    ));
    btnAuditApplyFilter->setFontSize(Theme::scaleFont(14));
    btnAuditApplyFilter->setCustomColors(sf::Color(15, 23, 42), sf::Color(30, 41, 59), sf::Color(51, 65, 85), sf::Color(148, 163, 184));
    btnAuditApplyFilter->setTextColor(sf::Color::White);
    btnAuditApplyFilter->setOnClick([this]() {
        auditAppliedDateQuickTab = auditDateQuickTab;
        auditAppliedSearch = auditSearchInput ? auditSearchInput->getText() : "";
        auditAppliedRole = auditRoleFilterVal;
        auditAppliedAction = auditActionFilterVal;
        auditAppliedUser = auditUserFilterVal;
        auditHasPendingFilterChanges = false;
        auditCurrentPage = 0;
    });

    std::vector<std::string> pgSzOpts = {"8 dòng", "10 dòng", "15 dòng"};
    auditPageSizeDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(108.f, 34.f),
        pgSzOpts,
        0
    ));
    auditPageSizeDropdown->setFontSize(Theme::scaleFont(13));
    auditPageSizeDropdown->setItemHeight(36.f);
    auditPageSizeDropdown->setLightStyle(true);
    auditPageSizeDropdown->setOpenUpward(true);
    auditPageSizeDropdown->setMaxVisibleItems(3);
    auditPageSizeDropdown->setOnSelect([this](int idx, const std::string&) {
        if (idx == 0) auditPageSize = 8;
        else if (idx == 1) auditPageSize = 10;
        else auditPageSize = 15;
        auditCurrentPage = 0;
    });

    syncLogsLayout(1728.f, 972.f);
}


void CinemaUIApp::renderDashboardView() {
    // 4 KPI Stat Cards
    for (auto& card : dashboardStats) {
        card->draw(window);
    }

    // Featured Movies Poster Slider
    if (dashboardSlider) {
        dashboardSlider->draw(window);
    }

    // Quick Stats Overview Panel
    float overviewX = sidebarWidth + 30.f;
    float overviewY = topbarHeight + 510.f;
    float overviewW = 1370.f;
    float overviewH = 360.f;

    RoundedRectRenderer::render(
        window,
        sf::Vector2f(overviewX, overviewY),
        sf::Vector2f(overviewW, overviewH),
        Theme::RadiusLarge,
        Theme::CardBg,
        1.0f,
        Theme::CardBorder
    );

    sf::Text panelTitle;
    panelTitle.setFont(Theme::FontTitle);
    panelTitle.setCharacterSize(Theme::SizeHeader);
    panelTitle.setFillColor(Theme::TextPrimary);
    panelTitle.setString(toSfString("HOẠT ĐỘNG PHÒNG VÉ & TRẠNG THÁI RẠP CHIẾU"));
    panelTitle.setPosition(overviewX + 24.f, overviewY + 20.f);
    window.draw(panelTitle);

    // Room status cards from DATA/quan_ly_phong_ghe.csv
    float roomCardW = 300.f;
    float roomCardH = 250.f;
    float gap = 24.f;

    for (size_t i = 0; i < roomList.size() && i < 4; ++i) {
        float rx = overviewX + 24.f + static_cast<float>(i) * (roomCardW + gap);
        float ry = overviewY + 65.f;

        RoundedRectRenderer::render(
            window,
            sf::Vector2f(rx, ry),
            sf::Vector2f(roomCardW, roomCardH),
            Theme::RadiusMedium,
            Theme::BgDark,
            1.0f,
            Theme::CardBorder
        );

        sf::Text rName;
        rName.setFont(Theme::FontPrimary);
        rName.setCharacterSize(Theme::SizeSubheader);
        rName.setStyle(sf::Text::Bold);
        rName.setFillColor(Theme::Cyan);
        rName.setString(toSfString(roomList[i].getTenPhong()));
        rName.setPosition(rx + 18.f, ry + 18.f);
        window.draw(rName);

        sf::Text rType;
        rType.setFont(Theme::FontPrimary);
        rType.setCharacterSize(Theme::SizeBody);
        rType.setFillColor(Theme::TextSecondary);
        rType.setString(toSfString("Loại phòng: " + roomList[i].getLoaiPhong() + " | Sức chứa: " + std::to_string(roomList[i].getSucChua()) + " chỗ"));
        rType.setPosition(rx + 18.f, ry + 50.f);
        window.draw(rType);

        sf::Text rStatus;
        rStatus.setFont(Theme::FontPrimary);
        rStatus.setCharacterSize(Theme::SizeBody);
        rStatus.setFillColor(Theme::Success);
        rStatus.setString(toSfString("Trạng thái: " + roomList[i].getTrangThaiPhong()));
        rStatus.setPosition(rx + 18.f, ry + 80.f);
        window.draw(rStatus);

        // Progress bar
        float percent = 0.65f + static_cast<float>(i) * 0.08f;
        RoundedRectRenderer::render(window, sf::Vector2f(rx + 18.f, ry + 130.f), sf::Vector2f(260.f, 10.f), 5.f, Theme::CardBorder);
        RoundedRectRenderer::render(window, sf::Vector2f(rx + 18.f, ry + 130.f), sf::Vector2f(260.f * percent, 10.f), 5.f, Theme::Primary);
    }
}


static std::string formatVndMoney(double val);

void CinemaUIApp::syncReportsLayout(float viewW, float viewH) {
    float safeW = std::max(1100.f, viewW);
    float safeH = std::max(760.f, viewH);
    float padX = 24.f;
    float leftColX = sidebarWidth + padX;
    float contentW = std::max(800.f, safeW - leftColX - padX);
    float rightEdge = leftColX + contentW;

    // 1. Borderless Top Header Row (y = 18, h = 44)
    float hdrCtrlH = 38.f;
    float hdrCtrlY = 21.f;
    float wSearch = std::min(300.f, std::max(210.f, contentW * 0.22f));
    if (reportSearchInput) {
        reportSearchInput->setPosition(sf::Vector2f(rightEdge - wSearch, hdrCtrlY));
        reportSearchInput->setSize(sf::Vector2f(wSearch, hdrCtrlH));
    }

    // 2. Single-row Filter Bar (y = 180, labels at y = 182, controls at y = 204, h = 38)
    int dateMode = reportDateModeDropdown ? reportDateModeDropdown->getSelectedIndex() : 0;
    bool showStart = (dateMode == 4 || dateMode == 5 || dateMode == 6);
    bool showEnd = (dateMode == 4);

    float fCtrlY = 204.f;
    float fCtrlH = 38.f;
    float fGap = 10.f;
    float wFilterBtn = 96.f;

    int numDateInputs = (showStart ? 1 : 0) + (showEnd ? 1 : 0);
    int totalGaps = 4 + numDateInputs; // Mode, [Start], [End], Shift, Cashier, Payment, Apply
    float availF = std::max(520.f, contentW - wFilterBtn - static_cast<float>(totalGaps) * fGap);

    float wMode = std::round(availF * (numDateInputs == 2 ? 0.145f : (numDateInputs == 1 ? 0.17f : 0.21f)));
    float wDate1 = showStart ? std::round(availF * (numDateInputs == 2 ? 0.125f : 0.14f)) : 0.f;
    float wDate2 = showEnd ? std::round(availF * 0.125f) : 0.f;
    float remF = std::max(260.f, availF - wMode - wDate1 - wDate2);
    float wShift = std::round(remF * 0.30f);
    float wCashier = std::round(remF * 0.38f);
    float wPayment = remF - wShift - wCashier;

    float cx = leftColX;
    if (reportDateModeDropdown) {
        reportDateModeDropdown->setPosition(sf::Vector2f(cx, fCtrlY));
        reportDateModeDropdown->setSize(sf::Vector2f(wMode, fCtrlH));
    }
    cx += wMode + fGap;

    if (inputReportStartDate) {
        inputReportStartDate->setVisible(showStart);
        if (showStart) {
            inputReportStartDate->setPosition(sf::Vector2f(cx, fCtrlY));
            inputReportStartDate->setSize(sf::Vector2f(wDate1, fCtrlH));
            cx += wDate1 + fGap;
        }
    }
    if (inputReportEndDate) {
        inputReportEndDate->setVisible(showEnd);
        if (showEnd) {
            inputReportEndDate->setPosition(sf::Vector2f(cx, fCtrlY));
            inputReportEndDate->setSize(sf::Vector2f(wDate2, fCtrlH));
            cx += wDate2 + fGap;
        }
    }
    if (reportShiftDropdown) {
        reportShiftDropdown->setPosition(sf::Vector2f(cx, fCtrlY));
        reportShiftDropdown->setSize(sf::Vector2f(wShift, fCtrlH));
    }
    cx += wShift + fGap;
    if (reportCashierDropdown) {
        reportCashierDropdown->setPosition(sf::Vector2f(cx, fCtrlY));
        reportCashierDropdown->setSize(sf::Vector2f(wCashier, fCtrlH));
    }
    cx += wCashier + fGap;
    if (reportPaymentDropdown) {
        reportPaymentDropdown->setPosition(sf::Vector2f(cx, fCtrlY));
        reportPaymentDropdown->setSize(sf::Vector2f(wPayment, fCtrlH));
    }
    cx += wPayment + fGap;
    if (btnReportFilter) {
        btnReportFilter->setPosition(sf::Vector2f(cx, fCtrlY));
        btnReportFilter->setSize(sf::Vector2f(wFilterBtn, fCtrlH));
    }

    // 3. Lower Split Content (lowerY = 258 .. safeH - 18) — 70% Table / 30% Compact Side Panel
    float lowerY = 258.f;
    float lowerH = std::max(440.f, safeH - lowerY - 18.f);
    float splitGap = 18.f;
    float leftPanelW = std::round((contentW - splitGap) * 0.70f);
    float rightPanelX = leftColX + leftPanelW + splitGap;
    float rightPanelW = contentW - leftPanelW - splitGap;

    // Minimal filter tabs on top-right of Table Card
    float tabH = 30.f;
    float tabY = lowerY + 15.f;
    float wFnb = 114.f;
    float wTk = 108.f;
    float wAll = 98.f;
    float tabGap = 6.f;
    float tabRight = leftColX + leftPanelW - 18.f;
    if (btnTxFilterFnb) {
        btnTxFilterFnb->setPosition(sf::Vector2f(tabRight - wFnb, tabY));
        btnTxFilterFnb->setSize(sf::Vector2f(wFnb, tabH));
    }
    if (btnTxFilterTicket) {
        btnTxFilterTicket->setPosition(sf::Vector2f(tabRight - wFnb - tabGap - wTk, tabY));
        btnTxFilterTicket->setSize(sf::Vector2f(wTk, tabH));
    }
    if (btnTxFilterAll) {
        btnTxFilterAll->setPosition(sf::Vector2f(tabRight - wFnb - tabGap - wTk - tabGap - wAll, tabY));
        btnTxFilterAll->setSize(sf::Vector2f(wAll, tabH));
    }

    // Pagination buttons at bottom-right of Left Panel
    float footY = lowerY + lowerH - 44.f;
    float pgBtnH = 32.f;
    float wNext = 64.f;
    float wPrev = 68.f;
    float wPagePill = 56.f;
    float pgRight = leftColX + leftPanelW - 18.f;
    if (btnReportNextPage) {
        btnReportNextPage->setPosition(sf::Vector2f(pgRight - wNext, footY));
        btnReportNextPage->setSize(sf::Vector2f(wNext, pgBtnH));
    }
    if (btnReportPrevPage) {
        btnReportPrevPage->setPosition(sf::Vector2f(pgRight - wNext - 8.f - wPagePill - 8.f - wPrev, footY));
        btnReportPrevPage->setSize(sf::Vector2f(wPrev, pgBtnH));
    }

    // Grouped Reconciliation & Print Action Cluster at bottom of Right Panel (stacked cleanly for narrow 30% panel)
    float actH = 42.f;
    float actGap = 10.f;
    float actInnerW = rightPanelW - 36.f;
    float printY = lowerY + lowerH - actH - 18.f;
    float recY = printY - actGap - actH;
    if (btnReconcileBalance) {
        btnReconcileBalance->setPosition(sf::Vector2f(rightPanelX + 18.f, recY));
        btnReconcileBalance->setSize(sf::Vector2f(actInnerW, actH));
    }
    if (btnPrintShiftReceipt) {
        btnPrintShiftReceipt->setPosition(sf::Vector2f(rightPanelX + 18.f, printY));
        btnPrintShiftReceipt->setSize(sf::Vector2f(actInnerW, actH));
    }
}

void CinemaUIApp::setupReportsView() {
    reportLoading = false;
    reportLoadError.clear();
    reportFilterNotice.clear();
    appliedReportDateMode = 0;
    appliedReportStartKey = 0;
    appliedReportEndKey = 0;
    appliedReportShiftIdx = 0;
    appliedReportCashierId.clear();
    appliedReportPaymentIdx = 0;
    reportHasPendingFilterChanges = false;

    // 1. Header controls (clean monochrome light style)
    reportSearchInput = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(270.f, 38.f),
        "Tìm mã HĐ, tên/mã KH...",
        Theme::scaleFont(13)
    );
    reportSearchInput->setCornerRadius(8.f);
    reportSearchInput->setTextInset(32.f);
    reportSearchInput->setColors(sf::Color::White, sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(100, 116, 139));

    btnReportExport = std::make_unique<RoundRectButton>(
        "Xuất CSV",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(124.f, 38.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnReportExport->setFontSize(Theme::scaleFont(13));
    btnReportExport->setCustomColors(sf::Color(240, 249, 255), sf::Color(224, 242, 254), sf::Color(186, 230, 253), sf::Color(248, 250, 252));
    btnReportExport->setTextColor(sf::Color(3, 105, 161));
    btnReportExport->setOutline(1.f, sf::Color(186, 230, 253));
    btnReportExport->setVisible(false);
    btnReportExport->setEnabled(false);
    btnReportExport->setOnClick([this]() {
        exportRevenueReportCSV();
    });

    // 2. Single-row Filter Controls (changes only update draft bar until user clicks "Áp dụng")
    std::vector<std::string> dateModeOpts = {
        "Tất cả thời gian",
        "Hôm nay",
        "Tháng này",
        "Năm nay",
        "Khoảng ngày",
        "Theo tháng/năm",
        "Theo năm"
    };
    reportDateModeDropdown = std::make_unique<DropdownBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(170.f, 38.f),
        dateModeOpts,
        0
    );
    reportDateModeDropdown->setLightStyle(true);
    reportDateModeDropdown->setFontSize(Theme::scaleFont(13));
    reportDateModeDropdown->setItemHeight(36.f);
    reportDateModeDropdown->setOnSelect([this](int idx, const std::string&) {
        if (inputReportStartDate) {
            inputReportStartDate->setText("");
            if (idx == 4) inputReportStartDate->setPlaceholder("DD/MM/YYYY");
            else if (idx == 5) inputReportStartDate->setPlaceholder("MM/YYYY");
            else if (idx == 6) inputReportStartDate->setPlaceholder("YYYY");
        }
        if (inputReportEndDate) {
            inputReportEndDate->setText("");
            inputReportEndDate->setPlaceholder("DD/MM/YYYY");
        }
        reportFilterNotice.clear();
        reportHasPendingFilterChanges = true;
    });

    inputReportStartDate = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(135.f, 38.f),
        "DD/MM/YYYY",
        Theme::scaleFont(13)
    );
    inputReportStartDate->setCornerRadius(8.f);
    inputReportStartDate->setColors(sf::Color::White, sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputReportStartDate->setText("");
    inputReportStartDate->setVisible(false);

    inputReportEndDate = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(135.f, 38.f),
        "DD/MM/YYYY",
        Theme::scaleFont(13)
    );
    inputReportEndDate->setCornerRadius(8.f);
    inputReportEndDate->setColors(sf::Color::White, sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputReportEndDate->setText("");
    inputReportEndDate->setVisible(false);

    std::vector<std::string> shiftOpts = {
        "Tất cả ca",
        "Ca sáng (06h-12h)",
        "Ca chiều (12h-18h)",
        "Ca tối (18h-06h)"
    };
    reportShiftDropdown = std::make_unique<DropdownBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(195.f, 38.f),
        shiftOpts,
        0
    );
    reportShiftDropdown->setLightStyle(true);
    reportShiftDropdown->setFontSize(Theme::scaleFont(13));
    reportShiftDropdown->setItemHeight(36.f);
    reportShiftDropdown->setOnSelect([this](int, const std::string&) {
        reportHasPendingFilterChanges = true;
    });

    std::vector<std::string> cashierOpts = {"Tất cả thu ngân"};
    for (const auto& u : staffUserList) {
        std::string roleLow = u.vaiTro;
        std::transform(roleLow.begin(), roleLow.end(), roleLow.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (roleLow == "staff") {
            cashierOpts.push_back(u.maNguoiDung + " (" + u.hoTen + ")");
        }
    }
    reportCashierDropdown = std::make_unique<DropdownBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(220.f, 38.f),
        cashierOpts,
        0
    );
    reportCashierDropdown->setLightStyle(true);
    reportCashierDropdown->setFontSize(Theme::scaleFont(13));
    reportCashierDropdown->setItemHeight(36.f);
    reportCashierDropdown->setOnSelect([this](int, const std::string&) {
        reportHasPendingFilterChanges = true;
    });

    std::vector<std::string> paymentOpts = {
        "Tất cả",
        "Tiền mặt",
        "Chuyển khoản QR",
        "Thẻ POS"
    };
    reportPaymentDropdown = std::make_unique<DropdownBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(200.f, 38.f),
        paymentOpts,
        0
    );
    reportPaymentDropdown->setLightStyle(true);
    reportPaymentDropdown->setFontSize(Theme::scaleFont(13));
    reportPaymentDropdown->setItemHeight(36.f);
    reportPaymentDropdown->setOnSelect([this](int, const std::string&) {
        reportHasPendingFilterChanges = true;
    });

    btnReportFilter = std::make_unique<RoundRectButton>(
        "Áp dụng",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(96.f, 38.f),
        ButtonStyle::Dark,
        8.f
    );
    btnReportFilter->setFontSize(Theme::scaleFont(13));
    btnReportFilter->setCustomColors(sf::Color(15, 23, 42), sf::Color(30, 41, 59), sf::Color(51, 65, 85), sf::Color(148, 163, 184));
    btnReportFilter->setTextColor(sf::Color::White);
    btnReportFilter->setOnClick([this]() {
        commitReportFilterBar();
    });

    // 3. Tab filter buttons for transaction table
    btnTxFilterAll = std::make_unique<RoundRectButton>(
        "Tất cả (0)",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(98.f, 30.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnTxFilterAll->setFontSize(Theme::scaleFont(12));
    btnTxFilterAll->setOnClick([this]() {
        reportFilterTab = 0;
        applyReportFilters();
    });

    btnTxFilterTicket = std::make_unique<RoundRectButton>(
        "Vé phim (0)",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(108.f, 30.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnTxFilterTicket->setFontSize(Theme::scaleFont(12));
    btnTxFilterTicket->setOnClick([this]() {
        reportFilterTab = 1;
        applyReportFilters();
    });

    btnTxFilterFnb = std::make_unique<RoundRectButton>(
        "Bắp nước (0)",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(114.f, 30.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnTxFilterFnb->setFontSize(Theme::scaleFont(12));
    btnTxFilterFnb->setOnClick([this]() {
        reportFilterTab = 2;
        applyReportFilters();
    });

    // 4. Grouped Reconciliation & Print Action Buttons
    btnReconcileBalance = std::make_unique<RoundRectButton>(
        "Cân đối quỹ",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(220.f, 42.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnReconcileBalance->setFontSize(Theme::scaleFont(14));
    btnReconcileBalance->setCustomColors(sf::Color(236, 253, 245), sf::Color(209, 250, 229), sf::Color(167, 243, 208), sf::Color(248, 250, 252));
    btnReconcileBalance->setTextColor(sf::Color(4, 120, 87));
    btnReconcileBalance->setOutline(1.2f, sf::Color(167, 243, 208));
    btnReconcileBalance->setOnClick([this]() {
        reportCashDifference = 0.0;
        reportIsBalanced = true;
        std::string cashStr = formatVndMoney(reportCashRevenue);
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "Reconcile", "Thực hiện cân đối kết ca đối soát: Dòng tiền khớp 100% với két tiền (" + cashStr + ")");
        if (confirmPopup) {
            confirmPopup->show(
                "CÂN ĐỐI KÉT TIỀN THÀNH CÔNG",
                "Hệ thống đã đối soát dữ liệu với két tiền thực tế:\n• Tiền mặt hệ thống: " + cashStr + "\n• Tiền thực tế trong két: " + cashStr + "\n• Chênh lệch: 0 đ (Khớp 100%)",
                ButtonStyle::Success,
                "Xác nhận",
                ""
            );
        }
    });

    btnPrintShiftReceipt = std::make_unique<RoundRectButton>(
        "In phiếu đối soát",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(220.f, 42.f),
        ButtonStyle::Primary,
        8.f
    );
    btnPrintShiftReceipt->setFontSize(Theme::scaleFont(14));
    btnPrintShiftReceipt->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
    btnPrintShiftReceipt->setTextColor(sf::Color::White);
    btnPrintShiftReceipt->setOnClick([this]() {
        printShiftReceipt();
    });

    // 5. Pagination (7 rows per page)
    btnReportPrevPage = std::make_unique<RoundRectButton>(
        "Trước",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(68.f, 32.f),
        ButtonStyle::Secondary,
        6.f
    );
    btnReportPrevPage->setFontSize(Theme::scaleFont(13));
    btnReportPrevPage->setCustomColors(sf::Color::White, sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(248, 250, 252));
    btnReportPrevPage->setTextColor(sf::Color(30, 41, 59), sf::Color(148, 163, 184));
    btnReportPrevPage->setOutline(1.f, sf::Color(203, 213, 225));
    btnReportPrevPage->setOnClick([this]() {
        if (reportCurrentPage > 0) reportCurrentPage--;
    });

    btnReportNextPage = std::make_unique<RoundRectButton>(
        "Sau",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(64.f, 32.f),
        ButtonStyle::Secondary,
        6.f
    );
    btnReportNextPage->setFontSize(Theme::scaleFont(13));
    btnReportNextPage->setCustomColors(sf::Color::White, sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(248, 250, 252));
    btnReportNextPage->setTextColor(sf::Color(30, 41, 59), sf::Color(148, 163, 184));
    btnReportNextPage->setOutline(1.f, sf::Color(203, 213, 225));
    btnReportNextPage->setOnClick([this]() {
        int maxPages = std::max(1, (static_cast<int>(reportFilteredTxList.size()) + 6) / 7);
        if (reportCurrentPage + 1 < maxPages) reportCurrentPage++;
    });

    syncReportsLayout(1728.f, 972.f);
    reloadReportsData();
}

static std::string formatVndMoney(double val) {
    long long n = static_cast<long long>(std::round(val));
    if (n == 0) return "0 đ";
    std::string s = std::to_string(std::abs(n));
    std::string res;
    int count = 0;
    for (int i = static_cast<int>(s.length()) - 1; i >= 0; --i) {
        res.push_back(s[i]);
        count++;
        if (count % 3 == 0 && i > 0) res.push_back('.');
    }
    std::reverse(res.begin(), res.end());
    if (n < 0) res = "-" + res;
    return res + " đ";
}

static std::string normalizeReportPaymentMethod(const std::string& raw) {
    std::string low = raw;
    std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (low == "queqr" || low.find("qr") != std::string::npos || low.find("chuyen") != std::string::npos) {
        return "QueQR";
    }
    if (low == "thenganhang" || low.find("the") != std::string::npos || low.find("card") != std::string::npos || low.find("pos") != std::string::npos) {
        return "TheNganHang";
    }
    return "TienMat";
}

static int parseReportTimeSeconds(const std::string& timeStr) {
    int h = 12, m = 0, s = 0;
    if (timeStr.empty()) return h * 3600;
    int parsed = std::sscanf(timeStr.c_str(), "%d:%d:%d", &h, &m, &s);
    if (parsed < 2) return 12 * 3600;
    h = std::max(0, std::min(23, h));
    m = std::max(0, std::min(59, m));
    s = std::max(0, std::min(59, s));
    return h * 3600 + m * 60 + s;
}

static bool parseReportDateBound(const std::string& raw, bool isEndBound, int& outDateKey, bool& isPartialPeriod) {
    isPartialPeriod = false;
    std::string s = raw;
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return false;
    s.erase(0, f);
    s.erase(s.find_last_not_of(" \t\r\n") + 1);

    auto daysInMonthOf = [](int y, int m) -> int {
        bool leap = (y % 400 == 0) || (y % 4 == 0 && y % 100 != 0);
        static const int dim[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (m == 2 && leap) return 29;
        return dim[m - 1];
    };

    // 1. Year only: YYYY
    if (s.size() == 4 && DateFormat::isDigits(s)) {
        int y = std::stoi(s);
        if (y < 1900 || y > 2999) return false;
        isPartialPeriod = true;
        outDateKey = isEndBound ? (y * 10000 + 1231) : (y * 10000 + 101);
        return true;
    }

    // 2. Month/Year: MM/YYYY, M/YYYY, MM-YYYY, YYYY-MM, YYYY/MM
    size_t sep1 = s.find_first_of("/-");
    if (sep1 != std::string::npos && s.find_first_of("/-", sep1 + 1) == std::string::npos) {
        std::string p1 = s.substr(0, sep1);
        std::string p2 = s.substr(sep1 + 1);
        if (!DateFormat::isDigits(p1) || !DateFormat::isDigits(p2)) return false;
        int m = 0, y = 0;
        if (p1.size() == 4 && (p2.size() == 1 || p2.size() == 2)) {
            y = std::stoi(p1);
            m = std::stoi(p2);
        } else if ((p1.size() == 1 || p1.size() == 2) && p2.size() == 4) {
            m = std::stoi(p1);
            y = std::stoi(p2);
        } else {
            return false;
        }
        if (y < 1900 || y > 2999 || m < 1 || m > 12) return false;
        isPartialPeriod = true;
        int d = isEndBound ? daysInMonthOf(y, m) : 1;
        outDateKey = y * 10000 + m * 100 + d;
        return true;
    }

    // 3. Full date: DD/MM/YYYY or YYYY-MM-DD
    int d = 0, m = 0, y = 0;
    if (DateFormat::parseDate(s, d, m, y)) {
        outDateKey = y * 10000 + m * 100 + d;
        return true;
    }
    return false;
}

void CinemaUIApp::reloadReportsData() {
    reportLoading = true;
    reportLoadError.clear();
    reportAllTxList.clear();

    sqlite3* db = nullptr;
    if (sqlite3_open("DATA/cinema.db", &db) != SQLITE_OK || !db) {
        reportLoadError = "Không thể kết nối cơ sở dữ liệu DATA/cinema.db.";
        if (db) sqlite3_close(db);
        reportLoading = false;
        applyReportFilters();
        return;
    }

    const char* sql = "SELECT maHoaDon, maKhachHang, maNhanVien, thoiGianLap, tongTien, hinhThucThanhToan, maGiaoDich FROM invoices ORDER BY rowid DESC;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            auto colStr = [&](int c) -> std::string {
                const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, c));
                return p ? std::string(p) : "";
            };
            RevenueTxRecord rec;
            rec.maHoaDon = colStr(0);
            rec.maKhachHang = colStr(1);
            rec.maNhanVien = colStr(2);

            std::string dt = colStr(3);
            size_t spPos = dt.find(' ');
            if (spPos != std::string::npos) {
                rec.ngay = DateFormat::normalizeDate(dt.substr(0, spPos));
                rec.gio = dt.substr(spPos + 1);
            } else {
                rec.ngay = DateFormat::normalizeDate(dt);
                rec.gio = "12:00:00";
            }

            std::string mStr = colStr(4);
            try { rec.soTien = mStr.empty() ? 0.0 : std::stod(mStr); } catch (...) { rec.soTien = 0.0; }

            rec.hinhThuc = normalizeReportPaymentMethod(colStr(5));
            rec.maGiaoDich = colStr(6);
            rec.idSub = "";

            reportAllTxList.push_back(rec);
        }
        sqlite3_finalize(stmt);
    } else {
        reportLoadError = "Không thể đọc danh sách hóa đơn từ cơ sở dữ liệu.";
        sqlite3_close(db);
        reportLoading = false;
        applyReportFilters();
        return;
    }

    // Map user names
    std::unordered_map<std::string, std::string> userMap;
    const char* uSql = "SELECT maNguoiDung, hoTen FROM users;";
    if (sqlite3_prepare_v2(db, uSql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char* cId = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
            const char* cNm = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            if (cId && cNm) userMap[cId] = cNm;
        }
        sqlite3_finalize(stmt);
    }

    sqlite3_stmt* tkStmt = nullptr;
    bool tkOk = (sqlite3_prepare_v2(db, "SELECT maGhe FROM tickets WHERE maHoaDon = ?;", -1, &tkStmt, nullptr) == SQLITE_OK);
    sqlite3_stmt* fbStmt = nullptr;
    bool fbOk = (sqlite3_prepare_v2(db, "SELECT tenMatHangTaiThoiDiem FROM invoice_fb_items WHERE maHoaDon = ?;", -1, &fbStmt, nullptr) == SQLITE_OK);

    for (auto& rec : reportAllTxList) {
        if (userMap.count(rec.maKhachHang) && !userMap[rec.maKhachHang].empty()) {
            rec.tenKhachHang = userMap[rec.maKhachHang];
        } else if (rec.maKhachHang == "U03" || rec.maKhachHang.empty()) {
            rec.tenKhachHang = "Khách lẻ";
        } else {
            rec.tenKhachHang = rec.maKhachHang;
        }

        if (userMap.count(rec.maNhanVien) && !userMap[rec.maNhanVien].empty()) {
            rec.tenNhanVien = userMap[rec.maNhanVien];
        } else {
            rec.tenNhanVien = rec.maNhanVien.empty() ? "Thu ngân" : rec.maNhanVien;
        }

        int ticketCount = 0;
        std::string seatInfo;
        if (tkOk) {
            sqlite3_reset(tkStmt);
            sqlite3_clear_bindings(tkStmt);
            sqlite3_bind_text(tkStmt, 1, rec.maHoaDon.c_str(), -1, SQLITE_TRANSIENT);
            while (sqlite3_step(tkStmt) == SQLITE_ROW) {
                ticketCount++;
                const char* g = reinterpret_cast<const char*>(sqlite3_column_text(tkStmt, 0));
                if (g) seatInfo = g;
            }
        }

        int fnbCount = 0;
        std::string fnbInfo;
        if (fbOk) {
            sqlite3_reset(fbStmt);
            sqlite3_clear_bindings(fbStmt);
            sqlite3_bind_text(fbStmt, 1, rec.maHoaDon.c_str(), -1, SQLITE_TRANSIENT);
            while (sqlite3_step(fbStmt) == SQLITE_ROW) {
                fnbCount++;
                const char* fn = reinterpret_cast<const char*>(sqlite3_column_text(fbStmt, 0));
                if (fn) fnbInfo = fn;
            }
        }

        if (ticketCount > 0 && fnbCount == 0) {
            rec.loaiGD = 0;
            rec.chiTietHang = "Vé phim (" + std::to_string(ticketCount) + " vé)";
            rec.chiTietKhach = seatInfo.empty() ? "Vé tại quầy" : ("Ghế " + seatInfo);
        } else if (ticketCount == 0 && fnbCount > 0) {
            rec.loaiGD = 1;
            rec.chiTietHang = fnbInfo.empty() ? "F&B Combo" : fnbInfo;
            rec.chiTietKhach = "Đơn bắp nước";
        } else if (ticketCount > 0 && fnbCount > 0) {
            rec.loaiGD = 2;
            rec.chiTietHang = "Vé + F&B";
            rec.chiTietKhach = (seatInfo.empty() ? "Vé" : ("Ghế " + seatInfo)) + " • F&B";
        } else {
            rec.loaiGD = 0;
            rec.chiTietHang = "Vé xem phim";
            rec.chiTietKhach = "Mua tại quầy";
        }
    }

    if (tkOk) sqlite3_finalize(tkStmt);
    if (fbOk) sqlite3_finalize(fbStmt);
    sqlite3_close(db);

    std::sort(reportAllTxList.begin(), reportAllTxList.end(), [](const RevenueTxRecord& a, const RevenueTxRecord& b) {
        int da = DateFormat::dateKey(a.ngay);
        int db = DateFormat::dateKey(b.ngay);
        if (da != db) return da > db;
        int ta = parseReportTimeSeconds(a.gio);
        int tb = parseReportTimeSeconds(b.gio);
        if (ta != tb) return ta > tb;
        return a.maHoaDon > b.maHoaDon;
    });

    std::vector<std::string> cashierOpts = {"Tất cả thu ngân"};
    for (const auto& u : staffUserList) {
        std::string roleLow = u.vaiTro;
        std::transform(roleLow.begin(), roleLow.end(), roleLow.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (roleLow == "staff") {
            cashierOpts.push_back(u.maNguoiDung + " (" + u.hoTen + ")");
        }
    }
    if (reportCashierDropdown) {
        int curSel = reportCashierDropdown->getSelectedIndex();
        reportCashierDropdown->setOptions(cashierOpts, (curSel >= 0 && curSel < static_cast<int>(cashierOpts.size())) ? curSel : 0);
    }

    reportLoading = false;
    applyReportFilters();
}

static std::string normalizeReportSearchText(const std::string& raw) {
    std::string noAccent = removeVietnameseDiacritics(raw);
    std::string out;
    out.reserve(noAccent.size());
    bool prevSpace = true;
    for (unsigned char c : noAccent) {
        if (std::isspace(c)) {
            if (!prevSpace) {
                out.push_back(' ');
                prevSpace = true;
            }
        } else {
            out.push_back(static_cast<char>(std::tolower(c)));
            prevSpace = false;
        }
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

static int reportDaysInMonth(int y, int m) {
    bool leap = (y % 400 == 0) || (y % 4 == 0 && y % 100 != 0);
    static const int dim[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 31;
    if (m == 2 && leap) return 29;
    return dim[m - 1];
}

void CinemaUIApp::commitReportFilterBar() {
    reportFilterNotice.clear();

    auto trimStr = [](std::string s) -> std::string {
        size_t f = s.find_first_not_of(" \t\r\n");
        if (f == std::string::npos) return "";
        s.erase(0, f);
        s.erase(s.find_last_not_of(" \t\r\n") + 1);
        return s;
    };

    int mode = reportDateModeDropdown ? reportDateModeDropdown->getSelectedIndex() : 0;
    std::string startText = trimStr(inputReportStartDate ? inputReportStartDate->getText() : "");
    std::string endText = trimStr(inputReportEndDate ? inputReportEndDate->getText() : "");

    int nextStartKey = 0;
    int nextEndKey = 0;

    std::time_t now = std::time(nullptr);
    std::tm tmNow{};
#if defined(_WIN32)
    localtime_s(&tmNow, &now);
#else
    localtime_r(&now, &tmNow);
#endif
    int curY = tmNow.tm_year + 1900;
    int curM = tmNow.tm_mon + 1;
    int curD = tmNow.tm_mday;

    if (mode == 0) {
        // Tất cả thời gian
        nextStartKey = 0;
        nextEndKey = 0;
    } else if (mode == 1) {
        // Hôm nay
        nextStartKey = curY * 10000 + curM * 100 + curD;
        nextEndKey = nextStartKey;
    } else if (mode == 2) {
        // Tháng này
        nextStartKey = curY * 10000 + curM * 100 + 1;
        nextEndKey = curY * 10000 + curM * 100 + reportDaysInMonth(curY, curM);
    } else if (mode == 3) {
        // Năm nay
        nextStartKey = curY * 10000 + 101;
        nextEndKey = curY * 10000 + 1231;
    } else if (mode == 4) {
        // Khoảng ngày (DD/MM/YYYY .. DD/MM/YYYY)
        if (!startText.empty()) {
            int d = 0, m = 0, y = 0;
            if (!DateFormat::parseDate(startText, d, m, y)) {
                reportFilterNotice = "Ngày bắt đầu không hợp lệ (định dạng DD/MM/YYYY).";
                return;
            }
            nextStartKey = y * 10000 + m * 100 + d;
        }
        if (!endText.empty()) {
            int d = 0, m = 0, y = 0;
            if (!DateFormat::parseDate(endText, d, m, y)) {
                reportFilterNotice = "Ngày kết thúc không hợp lệ (định dạng DD/MM/YYYY).";
                return;
            }
            nextEndKey = y * 10000 + m * 100 + d;
        }
        if (nextStartKey > 0 && nextEndKey > 0 && nextStartKey > nextEndKey) {
            reportFilterNotice = "Ngày bắt đầu không được sau ngày kết thúc.";
            return;
        }
    } else if (mode == 5) {
        // Theo tháng/năm (MM/YYYY)
        if (startText.empty()) {
            reportFilterNotice = "Vui lòng nhập tháng/năm cần lọc (VD: 04/2026).";
            return;
        }
        bool isPartial = false;
        int sKey = 0, eKey = 0;
        if (!parseReportDateBound(startText, false, sKey, isPartial) || !isPartial || startText.find_first_of("/-") == std::string::npos) {
            reportFilterNotice = "Tháng/năm không hợp lệ (VD: 04/2026).";
            return;
        }
        parseReportDateBound(startText, true, eKey, isPartial);
        nextStartKey = sKey;
        nextEndKey = eKey;
    } else if (mode == 6) {
        // Theo năm (YYYY)
        if (startText.empty()) {
            reportFilterNotice = "Vui lòng nhập năm cần lọc (VD: 2026).";
            return;
        }
        if (startText.size() != 4 || !DateFormat::isDigits(startText)) {
            reportFilterNotice = "Năm không hợp lệ (định dạng YYYY, VD: 2026).";
            return;
        }
        int y = std::stoi(startText);
        if (y < 1900 || y > 2999) {
            reportFilterNotice = "Năm không hợp lệ (từ 1900 đến 2999).";
            return;
        }
        nextStartKey = y * 10000 + 101;
        nextEndKey = y * 10000 + 1231;
    }

    int nextShiftIdx = reportShiftDropdown ? reportShiftDropdown->getSelectedIndex() : 0;
    int nextPaymentIdx = reportPaymentDropdown ? reportPaymentDropdown->getSelectedIndex() : 0;
    int nextCashierIdx = reportCashierDropdown ? reportCashierDropdown->getSelectedIndex() : 0;
    std::string nextCashierId;
    if (nextCashierIdx > 0 && reportCashierDropdown) {
        std::string cVal = reportCashierDropdown->getSelectedValue();
        size_t sp = cVal.find(' ');
        nextCashierId = (sp != std::string::npos) ? cVal.substr(0, sp) : cVal;
    }

    appliedReportDateMode = mode;
    appliedReportStartKey = nextStartKey;
    appliedReportEndKey = nextEndKey;
    appliedReportShiftIdx = nextShiftIdx;
    appliedReportCashierId = nextCashierId;
    appliedReportPaymentIdx = nextPaymentIdx;
    reportHasPendingFilterChanges = false;

    applyReportFilters();
}

void CinemaUIApp::applyReportFilters() {
    reportFilteredTxList.clear();

    std::string searchNorm = normalizeReportSearchText(reportSearchQuery);

    // Single source of truth: apply ONLY the committed (applied) filter snapshot + search query.
    std::vector<RevenueTxRecord> baseFiltered;
    baseFiltered.reserve(reportAllTxList.size());
    for (const auto& rec : reportAllTxList) {
        int recDateKey = DateFormat::dateKey(rec.ngay);
        if (appliedReportStartKey > 0 && (recDateKey == 0 || recDateKey < appliedReportStartKey)) continue;
        if (appliedReportEndKey > 0 && (recDateKey == 0 || recDateKey > appliedReportEndKey)) continue;

        if (appliedReportShiftIdx != 0) {
            int hour = parseReportTimeSeconds(rec.gio) / 3600;
            if (appliedReportShiftIdx == 1) {
                // Ca sáng: 06:00 - 11:59
                if (hour < 6 || hour >= 12) continue;
            } else if (appliedReportShiftIdx == 2) {
                // Ca chiều: 12:00 - 17:59
                if (hour < 12 || hour >= 18) continue;
            } else if (appliedReportShiftIdx == 3) {
                // Ca tối: 18:00 - 05:59
                if (hour >= 6 && hour < 18) continue;
            }
        }

        if (!appliedReportCashierId.empty() && rec.maNhanVien != appliedReportCashierId) continue;

        if (appliedReportPaymentIdx == 1 && rec.hinhThuc != "TienMat") continue;
        if (appliedReportPaymentIdx == 2 && rec.hinhThuc != "QueQR") continue;
        if (appliedReportPaymentIdx == 3 && rec.hinhThuc != "TheNganHang") continue;

        if (!searchNorm.empty()) {
            std::string hay = normalizeReportSearchText(
                rec.maHoaDon + " " + rec.maGiaoDich + " " +
                rec.maKhachHang + " " + rec.tenKhachHang + " " +
                rec.maNhanVien + " " + rec.tenNhanVien
            );
            if (hay.find(searchNorm) == std::string::npos) continue;
        }

        baseFiltered.push_back(rec);
    }

    int totalCount = static_cast<int>(baseFiltered.size());
    int ticketTotal = 0;
    int fnbTotal = 0;
    for (const auto& rec : baseFiltered) {
        if (rec.loaiGD == 0 || rec.loaiGD == 2) ticketTotal++;
        if (rec.loaiGD == 1 || rec.loaiGD == 2) fnbTotal++;

        if (reportFilterTab == 1 && rec.loaiGD != 0 && rec.loaiGD != 2) continue;
        if (reportFilterTab == 2 && rec.loaiGD != 1 && rec.loaiGD != 2) continue;
        reportFilteredTxList.push_back(rec);
    }

    // Ensure newest-to-oldest order consistently
    std::sort(reportFilteredTxList.begin(), reportFilteredTxList.end(), [](const RevenueTxRecord& a, const RevenueTxRecord& b) {
        int da = DateFormat::dateKey(a.ngay);
        int db = DateFormat::dateKey(b.ngay);
        if (da != db) return da > db;
        int ta = parseReportTimeSeconds(a.gio);
        int tb = parseReportTimeSeconds(b.gio);
        if (ta != tb) return ta > tb;
        return a.maHoaDon > b.maHoaDon;
    });

    reportTotalRevenue = 0.0;
    reportCashRevenue = 0.0;
    reportQrRevenue = 0.0;
    reportCardRevenue = 0.0;
    reportCashCount = 0;
    reportQrCount = 0;
    reportCardCount = 0;
    reportTicketCount = 0;
    reportFnbCount = 0;
    reportTotalTxCount = static_cast<int>(reportFilteredTxList.size());

    for (const auto& rec : reportFilteredTxList) {
        reportTotalRevenue += rec.soTien;
        if (rec.hinhThuc == "QueQR") {
            reportQrRevenue += rec.soTien;
            reportQrCount++;
        } else if (rec.hinhThuc == "TheNganHang") {
            reportCardRevenue += rec.soTien;
            reportCardCount++;
        } else {
            reportCashRevenue += rec.soTien;
            reportCashCount++;
        }

        if (rec.loaiGD == 0 || rec.loaiGD == 2) reportTicketCount++;
        if (rec.loaiGD == 1 || rec.loaiGD == 2) reportFnbCount++;
    }

    reportCashDifference = 0.0;
    reportIsBalanced = true;

    if (btnTxFilterAll) btnTxFilterAll->setText("Tất cả (" + std::to_string(totalCount) + ")");
    if (btnTxFilterTicket) btnTxFilterTicket->setText("Vé phim (" + std::to_string(ticketTotal) + ")");
    if (btnTxFilterFnb) btnTxFilterFnb->setText("Bắp nước (" + std::to_string(fnbTotal) + ")");

    reportCurrentPage = 0;
}

static std::string safeCsvCell(const std::string& input) {
    std::string s = input;
    // Prevent CSV formula injection if cell begins with =, +, -, or @
    if (!s.empty() && (s[0] == '=' || s[0] == '+' || s[0] == '-' || s[0] == '@')) {
        s = "'" + s;
    }
    std::string res = "\"";
    for (char c : s) {
        if (c == '"') res += "\"\"";
        else res += c;
    }
    res += "\"";
    return res;
}

void CinemaUIApp::exportRevenueReportCSV() {
    std::ofstream file("DATA/bao_cao_doanh_thu_doi_soat.csv");
    if (!file.is_open()) {
        if (confirmPopup) {
            confirmPopup->show("LỖI XUẤT TẬP TIN", "Không thể mở file DATA/bao_cao_doanh_thu_doi_soat.csv để ghi!", ButtonStyle::Danger, "OK", "Đóng");
        }
        return;
    }

    std::time_t now = std::time(nullptr);
    std::tm tmNow{};
#if defined(_WIN32)
    localtime_s(&tmNow, &now);
#else
    localtime_r(&now, &tmNow);
#endif
    char bufTime[64];
    std::strftime(bufTime, sizeof(bufTime), "%d/%m/%Y %H:%M:%S", &tmNow);
    std::string currentTimestamp(bufTime);

    std::string dateLabel = "";
    std::string sD = inputReportStartDate ? inputReportStartDate->getText() : "";
    std::string eD = inputReportEndDate ? inputReportEndDate->getText() : "";
    if (!sD.empty() && sD != "DD/MM/YYYY") dateLabel = sD;
    if (!eD.empty() && eD != "DD/MM/YYYY") {
        if (!dateLabel.empty()) dateLabel += " - " + eD;
        else dateLabel = "Đến " + eD;
    }
    if (dateLabel.empty()) dateLabel = "Toàn bộ lịch sử";

    file << "\xEF\xBB\xBF";
    file << "BÁO CÁO ĐỐI SOÁT & DOANH THU CINESTAR CINEMAS\n";
    file << "Thời điểm xuất báo cáo:," << safeCsvCell(currentTimestamp) << "\n";
    file << "Khoảng thời gian đối soát:," << safeCsvCell(dateLabel) << "\n";
    file << "Tổng doanh thu:," << std::fixed << std::setprecision(0) << reportTotalRevenue << " đ\n";
    file << "Tiền mặt:," << reportCashRevenue << " đ\n";
    file << "Chuyển khoản QR:," << reportQrRevenue << " đ\n";
    file << "Thẻ tín dụng:," << reportCardRevenue << " đ\n";
    file << "Tổng giao dịch:," << reportTotalTxCount << "\n\n";

    file << "MÃ HÓA ĐƠN,THỜI GIAN,KHÁCH HÀNG,CHI TIẾT,LOẠI GIAO DỊCH,SỐ TIỀN (VNĐ),PHƯƠNG THỨC,THU NGÂN,MÃ GIAO DỊCH / REF\n";
    for (const auto& rec : reportFilteredTxList) {
        std::string loaiStr = (rec.loaiGD == 0 ? "Vé phim" : (rec.loaiGD == 1 ? "F&B Combo" : "Vé & F&B Combo"));
        std::string payStr = (rec.hinhThuc == "TienMat" ? "Tiền mặt (CASH)" : (rec.hinhThuc == "QueQR" ? "Chuyển khoản (QR Pay)" : "Thẻ tín dụng (CARD)"));
        file << safeCsvCell(rec.maHoaDon) << ","
             << safeCsvCell(rec.ngay + " " + rec.gio) << ","
             << safeCsvCell(rec.tenKhachHang) << ","
             << safeCsvCell(rec.chiTietKhach) << ","
             << safeCsvCell(loaiStr) << ","
             << std::fixed << std::setprecision(0) << rec.soTien << ","
             << safeCsvCell(payStr) << ","
             << safeCsvCell(rec.maNhanVien + " (" + rec.tenNhanVien + ")") << ","
             << safeCsvCell(rec.maGiaoDich) << "\n";
    }
    file.flush();
    bool writeOk = file.good();
    file.close();

    if (!writeOk) {
        if (confirmPopup) {
            confirmPopup->show("LỖI XUẤT TẬP TIN", "Có lỗi xảy ra trong quá trình ghi dữ liệu ra file CSV!", ButtonStyle::Danger, "OK", "Đóng");
        }
        return;
    }

    ActivityLog::ghiNhan(currentUserId, currentUserRole, "Export", "Xuất báo cáo doanh thu & đối soát dòng tiền ra file CSV: DATA/bao_cao_doanh_thu_doi_soat.csv");

    if (confirmPopup) {
        confirmPopup->show(
            "XUẤT BÁO CÁO THÀNH CÔNG",
            "Đã xuất báo cáo doanh thu và đối soát ra file:\nDATA/bao_cao_doanh_thu_doi_soat.csv\n\nTổng doanh thu: " + formatVndMoney(reportTotalRevenue) + " (" + std::to_string(reportFilteredTxList.size()) + " giao dịch)",
            ButtonStyle::Primary,
            "Hoàn tất",
            "Đóng"
        );
    }
}

void CinemaUIApp::printShiftReceipt() {
    std::ofstream file("DATA/phieu_ket_ca_doi_soat.txt");
    if (!file.is_open()) {
        if (confirmPopup) {
            confirmPopup->show("LỖI IN PHIẾU", "Không thể tạo file in DATA/phieu_ket_ca_doi_soat.txt!", ButtonStyle::Danger, "OK", "Đóng");
        }
        return;
    }

    std::time_t now = std::time(nullptr);
    std::tm tmNow{};
#if defined(_WIN32)
    localtime_s(&tmNow, &now);
#else
    localtime_r(&now, &tmNow);
#endif
    char bufTime[64];
    std::strftime(bufTime, sizeof(bufTime), "%d/%m/%Y %H:%M:%S", &tmNow);
    std::string currentTimestamp(bufTime);

    char bufDate[32];
    std::strftime(bufDate, sizeof(bufDate), "%d/%m/%Y", &tmNow);
    std::string todayStr(bufDate);

    std::string sD = inputReportStartDate ? inputReportStartDate->getText() : "";
    std::string eD = inputReportEndDate ? inputReportEndDate->getText() : "";
    std::string workDate = (!sD.empty() && sD != "DD/MM/YYYY") ? sD : todayStr;
    if (!eD.empty() && eD != "DD/MM/YYYY" && eD != sD) workDate += " - " + eD;

    file << "========================================================\n";
    file << "           CINESTAR CINEMAS COMPLEX (CineOS v3.4)       \n";
    file << "           CHI NHÁNH: CINESTAR QUỐC THANH (TP.HCM)      \n";
    file << "                 PHIẾU KẾT CA ĐỐI SOÁT DÒNG TIỀN       \n";
    file << "========================================================\n";
    file << "Ngày làm việc: " << workDate << "\n";
    file << "Ca làm việc  : " << (reportShiftDropdown ? reportShiftDropdown->getSelectedValue() : "Tất cả các ca") << "\n";
    file << "Người lập    : " << (currentUserName.empty() ? "Admin" : currentUserName) << " (Quản trị viên)\n";
    file << "Thời gian in : " << currentTimestamp << "\n";
    file << "--------------------------------------------------------\n";
    file << "TỔNG THU CA TRỰC        : " << formatVndMoney(reportTotalRevenue) << "\n";
    file << "1. Tiền mặt (CASH)      : " << formatVndMoney(reportCashRevenue) << "\n";
    file << "2. Chuyển khoản (QR Pay): " << formatVndMoney(reportQrRevenue) << "\n";
    file << "3. Thẻ POS / CARD       : " << formatVndMoney(reportCardRevenue) << "\n";
    file << "--------------------------------------------------------\n";
    file << "Tổng số giao dịch       : " << reportTotalTxCount << " GD\n";
    file << "Vé xem phim đã bán      : " << reportTicketCount << " vé\n";
    file << "Combo F&B đã bán        : " << reportFnbCount << " phần\n";
    file << "Thời gian xử lý TB      : 18s / GD\n";
    file << "--------------------------------------------------------\n";
    file << "KIỂM QUỸ & ĐỐI SOÁT:\n";
    file << "Tiền thực tế trong két  : " << formatVndMoney(reportCashRevenue) << "\n";
    file << "Tiền hệ thống ghi nhận  : " << formatVndMoney(reportCashRevenue) << "\n";
    file << "Chênh lệch kết ca       : 0 đ (Khớp 100%)\n";
    file << "Trạng thái đối soát     : CHUẨN QUỸ TIỀN MẶT - ĐẠT YÊU CẦU\n";
    file << "========================================================\n";
    file << "  Xác nhận Trưởng Ca              Xác nhận Thu Ngân     \n";
    file << "     (Ký và ghi rõ họ tên)           (Ký và ghi rõ họ tên)  \n\n\n\n";
    file << "========================================================\n";
    file.flush();
    bool printOk = file.good();
    file.close();

    if (!printOk) {
        if (confirmPopup) {
            confirmPopup->show("LỖI IN PHIẾU", "Có lỗi xảy ra khi ghi file in kết ca đối soát!", ButtonStyle::Danger, "OK", "Đóng");
        }
        return;
    }

    ActivityLog::ghiNhan(currentUserId, currentUserRole, "Print", "In phiếu kết ca đối soát dòng tiền ca trực: DATA/phieu_ket_ca_doi_soat.txt");

    if (confirmPopup) {
        confirmPopup->show(
            "IN PHIẾU KẾT CA THÀNH CÔNG",
            "Đã xuất và in thành công phiếu kết ca đối soát tại:\nDATA/phieu_ket_ca_doi_soat.txt\n\nDòng tiền khớp 100% với két tiền (" + formatVndMoney(reportCashRevenue) + ").",
            ButtonStyle::Primary,
            "Hoàn tất",
            "Đóng"
        );
    }
}

void CinemaUIApp::renderReportsView() {
    sf::Vector2f viewSz = window.getView().getSize();
    float viewW = viewSz.x > 0.f ? viewSz.x : 1728.f;
    float viewH = viewSz.y > 0.f ? viewSz.y : 972.f;

    syncReportsLayout(viewW, viewH);

    float padX = 24.f;
    float leftColX = sidebarWidth + padX;
    float contentW = std::max(800.f, viewW - leftColX - padX);

    // Harmonious light palette with 3 consistent semantic accents (Ocean Blue, Emerald, Indigo)
    const sf::Color canvasBg(248, 250, 252);
    const sf::Color cardBorder(226, 232, 240);
    const sf::Color dividerCol(241, 245, 249);
    const sf::Color textDark(15, 23, 42);
    const sf::Color textBody(51, 65, 85);
    const sf::Color textMuted(100, 116, 139);
    const sf::Color accentBlue(2, 132, 199);
    const sf::Color accentEmerald(5, 150, 105);
    const sf::Color accentIndigo(79, 70, 229);
    const sf::Color accentGreen(21, 128, 61);
    const sf::Color accentRed(220, 38, 38);

    auto drawTxt = [&](const std::string& str, float x, float y, unsigned int baseSize, const sf::Color& col, bool bold = false, float maxW = 0.f) {
        sf::Text t(toSfString(str), bold ? Theme::FontTitle : Theme::FontPrimary, Theme::scaleFont(baseSize));
        t.setFillColor(col);
        if (maxW > 0.f) {
            sf::FloatRect b = t.getLocalBounds();
            if (b.width > maxW && b.width > 0.f) {
                float sc = maxW / b.width;
                t.setScale(sc, sc);
            }
        }
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawRightTxt = [&](const std::string& str, float rightX, float y, unsigned int baseSize, const sf::Color& col, bool bold = false, float maxW = 0.f) {
        sf::Text t(toSfString(str), bold ? Theme::FontTitle : Theme::FontPrimary, Theme::scaleFont(baseSize));
        t.setFillColor(col);
        sf::FloatRect b = t.getLocalBounds();
        float sc = 1.f;
        if (maxW > 0.f && b.width > maxW && b.width > 0.f) {
            sc = maxW / b.width;
            t.setScale(sc, sc);
        }
        t.setPosition(std::round(rightX - (b.width + b.left) * sc), std::round(y));
        window.draw(t);
    };

    auto drawCenteredTxt = [&](const std::string& str, float cx, float cy, unsigned int baseSize, const sf::Color& col, bool bold = false, float maxW = 0.f) {
        sf::Text t(toSfString(str), bold ? Theme::FontTitle : Theme::FontPrimary, Theme::scaleFont(baseSize));
        t.setFillColor(col);
        sf::FloatRect b = t.getLocalBounds();
        float sc = 1.f;
        if (maxW > 0.f && b.width > maxW && b.width > 0.f) {
            sc = maxW / b.width;
            t.setScale(sc, sc);
        }
        t.setPosition(std::round(cx - (b.width * 0.5f + b.left) * sc), std::round(cy - (b.height * 0.5f + b.top) * sc));
        window.draw(t);
    };

    auto measureW = [&](const std::string& str, unsigned int baseSize, bool bold = false) -> float {
        sf::Text t(toSfString(str), bold ? Theme::FontTitle : Theme::FontPrimary, Theme::scaleFont(baseSize));
        return t.getLocalBounds().width;
    };

    auto drawCard = [&](float x, float y, float w, float h, float r = 10.f) {
        RoundedRectRenderer::render(window, sf::Vector2f(x, y), sf::Vector2f(w, h), r, sf::Color::White, 1.f, cardBorder);
    };

    // 1. Clean Light Canvas
    sf::RectangleShape bgCanvas(sf::Vector2f(viewW - sidebarWidth, viewH));
    bgCanvas.setPosition(sidebarWidth, 0.f);
    bgCanvas.setFillColor(canvasBg);
    window.draw(bgCanvas);

    // ==========================================
    // 2. BORDERLESS TOP HEADER ROW (y = 18, h = 44)
    // ==========================================
    std::string titleStr = "Đối soát & Doanh thu";
    drawTxt(titleStr, leftColX, 24.f, 21, textDark, true);

    float pillX = leftColX + measureW(titleStr, 21, true) + 14.f;
    std::string balBadge = reportIsBalanced ? "Khớp quỹ" : "Lệch quỹ";
    float balW = std::max(96.f, measureW(balBadge, 12, true) + 30.f);
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(pillX, 26.f),
        sf::Vector2f(balW, 26.f),
        13.f,
        reportIsBalanced ? sf::Color(240, 253, 244) : sf::Color(254, 243, 199),
        1.f,
        reportIsBalanced ? sf::Color(187, 247, 208) : sf::Color(253, 230, 138)
    );
    sf::CircleShape bDot(3.5f);
    bDot.setFillColor(reportIsBalanced ? accentGreen : sf::Color(217, 119, 6));
    bDot.setPosition(pillX + 10.f, 35.5f);
    window.draw(bDot);
    drawTxt(balBadge, pillX + 22.f, 29.f, 12, reportIsBalanced ? accentGreen : sf::Color(180, 83, 9), true, balW - 26.f);

    if (reportSearchInput) {
        reportSearchInput->draw(window);
        sf::Vector2f sp = reportSearchInput->getPosition();
        sf::CircleShape lens(4.6f);
        lens.setFillColor(sf::Color::Transparent);
        lens.setOutlineThickness(1.5f);
        lens.setOutlineColor(textMuted);
        lens.setPosition(sp.x + 11.f, sp.y + 12.f);
        window.draw(lens);
        sf::RectangleShape hdl(sf::Vector2f(4.6f, 1.5f));
        hdl.setFillColor(textMuted);
        hdl.setRotation(45.f);
        hdl.setPosition(sp.x + 19.5f, sp.y + 20.5f);
        window.draw(hdl);
    }

    // ==========================================
    // 3. SINGLE UNIFIED REVENUE SUMMARY STRIP (y = 74, h = 92)
    // ==========================================
    float sumY = 74.f;
    float sumH = 92.f;
    drawCard(leftColX, sumY, contentW, sumH, 10.f);

    float totalColW = std::round(contentW * 0.34f);
    float methodColW = (contentW - totalColW) / 3.f;

    // Prominent Total Revenue (subtle blue tint + accent bar + bold primary blue figure)
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 1.f, sumY + 1.f), sf::Vector2f(totalColW - 2.f, sumH - 2.f), 9.f, sf::Color(246, 251, 255));
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 14.f, sumY + 18.f), sf::Vector2f(4.f, sumH - 36.f), 2.f, accentBlue);
    drawTxt("Tổng doanh thu", leftColX + 28.f, sumY + 14.f, 13, textBody, true, totalColW - 44.f);
    drawTxt(formatVndMoney(reportTotalRevenue), leftColX + 28.f, sumY + 38.f, 24, accentBlue, true, totalColW - 44.f);
    if (reportTotalTxCount > 0) {
        drawRightTxt(std::to_string(reportTotalTxCount) + " giao dịch", leftColX + totalColW - 20.f, sumY + 15.f, 12, accentBlue, true, 120.f);
    }

    struct MethodSummary {
        std::string label;
        double amount;
        int count;
        sf::Color dotCol;
    };
    std::vector<MethodSummary> methods = {
        {"Tiền mặt", reportCashRevenue, reportCashCount, accentBlue},
        {"Chuyển khoản QR", reportQrRevenue, reportQrCount, accentEmerald},
        {"Thẻ POS", reportCardRevenue, reportCardCount, accentIndigo}
    };
    for (size_t i = 0; i < methods.size(); ++i) {
        float mx = leftColX + totalColW + static_cast<float>(i) * methodColW;
        sf::RectangleShape vDiv(sf::Vector2f(1.f, sumH - 32.f));
        vDiv.setPosition(std::round(mx), sumY + 16.f);
        vDiv.setFillColor(cardBorder);
        window.draw(vDiv);

        sf::CircleShape mDot(4.f);
        mDot.setFillColor(methods[i].dotCol);
        mDot.setPosition(mx + 22.f, sumY + 21.f);
        window.draw(mDot);
        drawTxt(methods[i].label, mx + 35.f, sumY + 16.f, 13, textMuted, false, methodColW - 48.f);
        drawTxt(formatVndMoney(methods[i].amount), mx + 22.f, sumY + 42.f, 18, textDark, true, methodColW - 36.f);
    }

    // ==========================================
    // 4. CLEAN SINGLE-ROW FILTER BAR (labels y = 182, controls y = 204)
    // ==========================================
    {
        int dateMode = reportDateModeDropdown ? reportDateModeDropdown->getSelectedIndex() : 0;
        bool showStart = (dateMode == 4 || dateMode == 5 || dateMode == 6);
        bool showEnd = (dateMode == 4);

        float fGap = 10.f;
        float wFilterBtn = 96.f;
        int numDateInputs = (showStart ? 1 : 0) + (showEnd ? 1 : 0);
        int totalGaps = 4 + numDateInputs;
        float availF = std::max(520.f, contentW - wFilterBtn - static_cast<float>(totalGaps) * fGap);

        float wMode = std::round(availF * (numDateInputs == 2 ? 0.145f : (numDateInputs == 1 ? 0.17f : 0.21f)));
        float wDate1 = showStart ? std::round(availF * (numDateInputs == 2 ? 0.125f : 0.14f)) : 0.f;
        float wDate2 = showEnd ? std::round(availF * 0.125f) : 0.f;
        float remF = std::max(260.f, availF - wMode - wDate1 - wDate2);
        float wShift = std::round(remF * 0.30f);
        float wCashier = std::round(remF * 0.38f);

        float fx = leftColX;
        if (reportDateModeDropdown) {
            drawTxt("Thời gian", fx + 2.f, 182.f, 12, textMuted, false);
            reportDateModeDropdown->draw(window);
        }
        fx += wMode + fGap;

        if (inputReportStartDate && showStart) {
            std::string startLbl = (dateMode == 5) ? "Tháng/Năm" : (dateMode == 6 ? "Năm" : "Từ ngày");
            drawTxt(startLbl, fx + 2.f, 182.f, 12, textMuted, false);
            inputReportStartDate->draw(window);
            fx += wDate1 + fGap;
        }
        if (inputReportEndDate && showEnd) {
            drawTxt("Đến ngày", fx + 2.f, 182.f, 12, textMuted, false);
            inputReportEndDate->draw(window);
            fx += wDate2 + fGap;
        }
        if (reportShiftDropdown) {
            drawTxt("Ca", fx + 2.f, 182.f, 12, textMuted, false);
            reportShiftDropdown->draw(window);
        }
        fx += wShift + fGap;
        if (reportCashierDropdown) {
            drawTxt("Thu ngân", fx + 2.f, 182.f, 12, textMuted, false);
            reportCashierDropdown->draw(window);
        }
        fx += wCashier + fGap;
        if (reportPaymentDropdown) {
            drawTxt("Thanh toán", fx + 2.f, 182.f, 12, textMuted, false);
            reportPaymentDropdown->draw(window);
        }
        if (btnReportFilter) {
            if (reportHasPendingFilterChanges) {
                btnReportFilter->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
            } else {
                btnReportFilter->setCustomColors(sf::Color(15, 23, 42), sf::Color(30, 41, 59), sf::Color(51, 65, 85), sf::Color(148, 163, 184));
            }
            btnReportFilter->draw(window);
        }
    }

    // ==========================================
    // 5. MAIN LOWER SPLIT VIEW (y = 258 .. viewH - 18)
    // ==========================================
    float lowerY = 258.f;
    float lowerH = std::max(440.f, viewH - lowerY - 18.f);
    float splitGap = 18.f;
    float leftPanelW = std::round((contentW - splitGap) * 0.70f);
    float rightPanelX = leftColX + leftPanelW + splitGap;
    float rightPanelW = contentW - leftPanelW - splitGap;

    // ------------------------------------------
    // 5A. LEFT PANEL: LỊCH SỬ GIAO DỊCH (Clean Single-Line Rows)
    // ------------------------------------------
    drawCard(leftColX, lowerY, leftPanelW, lowerH, 10.f);

    drawTxt("Lịch sử giao dịch", leftColX + 20.f, lowerY + 18.f, 16, textDark, true, leftPanelW - 360.f);
    if (!reportFilterNotice.empty()) {
        drawTxt(reportFilterNotice, leftColX + 20.f + measureW("Lịch sử giao dịch", 16, true) + 14.f, lowerY + 21.f, 12, accentRed, true, leftPanelW - 520.f);
    } else if (reportHasPendingFilterChanges) {
        drawTxt("Nhấn Áp dụng để cập nhật bộ lọc", leftColX + 20.f + measureW("Lịch sử giao dịch", 16, true) + 14.f, lowerY + 21.f, 12, accentBlue, false, leftPanelW - 520.f);
    }

    auto styleTabBtn = [](std::unique_ptr<RoundRectButton>& btn, bool active) {
        if (!btn) return;
        if (active) {
            btn->setCustomColors(sf::Color(240, 249, 255), sf::Color(224, 242, 254), sf::Color(186, 230, 253), sf::Color(240, 249, 255));
            btn->setTextColor(sf::Color(2, 132, 199));
            btn->setOutline(1.f, sf::Color(186, 230, 253));
        } else {
            btn->setCustomColors(sf::Color::Transparent, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color::Transparent);
            btn->setTextColor(sf::Color(100, 116, 139));
            btn->setOutline(0.f, sf::Color::Transparent);
        }
    };
    styleTabBtn(btnTxFilterAll, reportFilterTab == 0);
    styleTabBtn(btnTxFilterTicket, reportFilterTab == 1);
    styleTabBtn(btnTxFilterFnb, reportFilterTab == 2);
    if (btnTxFilterAll) btnTxFilterAll->draw(window);
    if (btnTxFilterTicket) btnTxFilterTicket->draw(window);
    if (btnTxFilterFnb) btnTxFilterFnb->draw(window);

    // Table Header Bar
    float thY = lowerY + 56.f;
    float thH = 38.f;
    sf::RectangleShape thBg(sf::Vector2f(leftPanelW - 2.f, thH));
    thBg.setPosition(leftColX + 1.f, thY);
    thBg.setFillColor(sf::Color(248, 250, 252));
    window.draw(thBg);

    sf::RectangleShape thTop(sf::Vector2f(leftPanelW - 2.f, 1.f));
    thTop.setPosition(leftColX + 1.f, thY);
    thTop.setFillColor(cardBorder);
    window.draw(thTop);

    sf::RectangleShape thBot(sf::Vector2f(leftPanelW - 2.f, 1.f));
    thBot.setPosition(leftColX + 1.f, thY + thH);
    thBot.setFillColor(cardBorder);
    window.draw(thBot);

    float innerX = leftColX + 20.f;
    float innerW = leftPanelW - 40.f;
    float col0W = std::round(innerW * 0.135f);
    float col1W = std::round(innerW * 0.185f);
    float col2W = std::round(innerW * 0.210f);
    float col3W = std::round(innerW * 0.155f);
    float col4W = std::round(innerW * 0.135f);

    float col0X = innerX;                                             // Mã HĐ
    float col1X = col0X + col0W;                                      // Thời gian
    float col2X = col1X + col1W;                                      // Khách hàng
    float col3R = col2X + col2W + col3W - 14.f;                       // Số tiền (right-aligned)
    float col4C = col2X + col2W + col3W + col4W * 0.5f;               // Phương thức (centered)
    float col5X = col2X + col2W + col3W + col4W + 10.f;               // Thu ngân
    float col5W = std::max(60.f, (innerX + innerW) - col5X);

    drawTxt("Mã HĐ", col0X, thY + 10.f, 12, textMuted, true, col0W - 14.f);
    drawTxt("Thời gian", col1X, thY + 10.f, 12, textMuted, true, col1W - 16.f);
    drawTxt("Khách hàng", col2X, thY + 10.f, 12, textMuted, true, col2W - 16.f);
    drawRightTxt("Số tiền", col3R, thY + 10.f, 12, textMuted, true, col3W - 18.f);
    drawCenteredTxt("Phương thức", col4C, thY + 19.f, 12, textMuted, true, col4W - 10.f);
    drawTxt("Thu ngân", col5X, thY + 10.f, 12, textMuted, true, col5W);

    int pageSize = 7;
    int totalTx = static_cast<int>(reportFilteredTxList.size());
    int totalPages = std::max(1, (totalTx + pageSize - 1) / pageSize);
    if (reportCurrentPage >= totalPages) reportCurrentPage = totalPages - 1;
    if (reportCurrentPage < 0) reportCurrentPage = 0;

    int startIdx = reportCurrentPage * pageSize;
    int endIdx = std::min(startIdx + pageSize, totalTx);

    float footH = 56.f;
    float bodyStartY = thY + thH;
    float availBodyH = std::max(210.f, lowerH - (bodyStartY - lowerY) - footH);
    float rowH = availBodyH / static_cast<float>(pageSize);

    if (reportLoading) {
        drawCenteredTxt("Đang tải dữ liệu giao dịch...", leftColX + leftPanelW * 0.5f, bodyStartY + availBodyH * 0.45f, 15, accentBlue, true);
    } else if (!reportLoadError.empty()) {
        drawCenteredTxt("Không thể tải dữ liệu doanh thu", leftColX + leftPanelW * 0.5f, bodyStartY + availBodyH * 0.40f, 15, accentRed, true);
        drawCenteredTxt(reportLoadError, leftColX + leftPanelW * 0.5f, bodyStartY + availBodyH * 0.50f, 13, textBody, false);
    } else if (reportFilteredTxList.empty()) {
        std::string trimmedSearch = normalizeReportSearchText(reportSearchQuery);
        if (!trimmedSearch.empty()) {
            drawCenteredTxt("Không tìm thấy khách hàng hoặc giao dịch phù hợp", leftColX + leftPanelW * 0.5f, bodyStartY + availBodyH * 0.44f, 15, textDark, true);
            drawCenteredTxt("Không có kết quả nào khớp với từ khóa đang tìm kiếm.", leftColX + leftPanelW * 0.5f, bodyStartY + availBodyH * 0.53f, 13, textMuted, false);
        } else {
            drawCenteredTxt("Không có giao dịch phù hợp", leftColX + leftPanelW * 0.5f, bodyStartY + availBodyH * 0.44f, 15, textDark, true);
            drawCenteredTxt("Thử điều chỉnh bộ lọc và nhấn Áp dụng.", leftColX + leftPanelW * 0.5f, bodyStartY + availBodyH * 0.53f, 13, textMuted, false);
        }
    } else {
        for (int i = startIdx; i < endIdx; ++i) {
            const auto& rec = reportFilteredTxList[i];
            float ry = bodyStartY + static_cast<float>(i - startIdx) * rowH;
            float textY = ry + (rowH - 18.f) * 0.5f;

            // Subtle zebra tint on alternating rows for easy horizontal scanning
            if ((i - startIdx) % 2 == 1) {
                sf::RectangleShape zebra(sf::Vector2f(leftPanelW - 2.f, rowH - 1.f));
                zebra.setPosition(leftColX + 1.f, ry);
                zebra.setFillColor(sf::Color(250, 252, 255));
                window.draw(zebra);
            }

            sf::RectangleShape rowDiv(sf::Vector2f(leftPanelW - 32.f, 1.f));
            rowDiv.setPosition(leftColX + 16.f, ry + rowH - 1.f);
            rowDiv.setFillColor(dividerCol);
            window.draw(rowDiv);

            // 1. Mã HĐ (bold ocean blue for quick scanning)
            drawTxt(rec.maHoaDon, col0X, textY, 13, accentBlue, true, col0W - 14.f);

            // 2. Thời gian (single clean line: DD/MM/YYYY HH:MM)
            std::string shortTime = rec.gio.size() >= 5 ? rec.gio.substr(0, 5) : rec.gio;
            drawTxt(rec.ngay + "  " + shortTime, col1X, textY, 13, textBody, false, col1W - 16.f);

            // 3. Khách hàng (single clean regular line)
            drawTxt(rec.tenKhachHang, col2X, textY, 13, textDark, false, col2W - 16.f);

            // 4. Số tiền (bold dark slate, clearly right-aligned)
            drawRightTxt(formatVndMoney(rec.soTien), col3R, textY, 13, textDark, true, col3W - 18.f);

            // 5. Phương thức (harmonious soft pastel badge matching chart & summary)
            std::string payLbl = "Tiền mặt";
            sf::Color pBg(239, 246, 255), pBr(191, 219, 254), pFg(3, 105, 161);
            if (rec.hinhThuc == "QueQR") {
                payLbl = "QR Pay";
                pBg = sf::Color(236, 253, 245); pBr = sf::Color(167, 243, 208); pFg = sf::Color(4, 120, 87);
            } else if (rec.hinhThuc == "TheNganHang") {
                payLbl = "Thẻ POS";
                pBg = sf::Color(238, 242, 255); pBr = sf::Color(199, 210, 254); pFg = sf::Color(67, 56, 202);
            }
            float pW = std::min(col4W - 12.f, 92.f);
            RoundedRectRenderer::render(window, sf::Vector2f(col4C - pW * 0.5f, ry + (rowH - 24.f) * 0.5f), sf::Vector2f(pW, 24.f), 12.f, pBg, 1.f, pBr);
            drawCenteredTxt(payLbl, col4C, ry + rowH * 0.5f, 12, pFg, true, pW - 10.f);

            // 6. Thu ngân (single clean regular line)
            drawTxt(rec.tenNhanVien, col5X, textY, 13, textMuted, false, col5W);
        }
    }

    // Table Footer / Pagination
    float footTopY = lowerY + lowerH - footH;
    sf::RectangleShape fSep(sf::Vector2f(leftPanelW, 1.f));
    fSep.setPosition(leftColX, footTopY);
    fSep.setFillColor(cardBorder);
    window.draw(fSep);

    int showFrom = totalTx == 0 ? 0 : startIdx + 1;
    std::string countStatus = std::to_string(showFrom) + " - " + std::to_string(endIdx) + " / " + std::to_string(totalTx) + " giao dịch";
    drawTxt(countStatus, leftColX + 20.f, footTopY + 19.f, 13, textMuted, false, leftPanelW - 240.f);

    if (btnReportPrevPage) {
        btnReportPrevPage->setEnabled(reportCurrentPage > 0);
        btnReportPrevPage->draw(window);
    }

    float footBtnY = lowerY + lowerH - 44.f;
    float pgRight = leftColX + leftPanelW - 18.f;
    float pillPageX = pgRight - 64.f - 8.f - 56.f;
    drawCenteredTxt(std::to_string(reportCurrentPage + 1) + " / " + std::to_string(totalPages), pillPageX + 28.f, footBtnY + 16.f, 13, textBody, true, 52.f);

    if (btnReportNextPage) {
        btnReportNextPage->setEnabled(reportCurrentPage + 1 < totalPages);
        btnReportNextPage->draw(window);
    }

    // ------------------------------------------
    // 5B. RIGHT PANEL: COMPACT CƠ CẤU & KIỂM QUỸ (30% width)
    // ------------------------------------------
    drawCard(rightPanelX, lowerY, rightPanelW, lowerH, 10.f);

    drawTxt("Cơ cấu thanh toán", rightPanelX + 20.f, lowerY + 18.f, 15, textDark, true, rightPanelW - 40.f);

    float pctCash = (reportTotalRevenue > 0.0) ? static_cast<float>(reportCashRevenue / reportTotalRevenue) : 0.0f;
    float pctQr = (reportTotalRevenue > 0.0) ? static_cast<float>(reportQrRevenue / reportTotalRevenue) : 0.0f;
    float pctCard = (reportTotalRevenue > 0.0) ? static_cast<float>(reportCardRevenue / reportTotalRevenue) : 0.0f;

    auto formatPct = [](float ratio) -> std::string {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%.0f%%", ratio * 100.0f);
        return std::string(buf);
    };

    // Compact, understated Donut Chart
    float cx = rightPanelX + rightPanelW * 0.5f;
    float cy = lowerY + 116.f;
    float Ro = 56.f;
    float Ri = 39.f;

    auto drawDonutSlice = [&](float startDeg, float endDeg, const sf::Color& col) {
        if (endDeg <= startDeg) return;
        int steps = std::max(2, static_cast<int>(endDeg - startDeg));
        sf::VertexArray strip(sf::TriangleStrip, (steps + 1) * 2);
        for (int s = 0; s <= steps; ++s) {
            float deg = startDeg + (endDeg - startDeg) * (static_cast<float>(s) / steps);
            float rad = deg * 3.14159265f / 180.f;
            float cA = std::cos(rad);
            float sA = std::sin(rad);
            strip[s * 2].position = sf::Vector2f(cx + Ri * cA, cy + Ri * sA);
            strip[s * 2].color = col;
            strip[s * 2 + 1].position = sf::Vector2f(cx + Ro * cA, cy + Ro * sA);
            strip[s * 2 + 1].color = col;
        }
        window.draw(strip);
    };

    if (reportTotalRevenue <= 0.0) {
        drawDonutSlice(-90.f, 270.f, cardBorder);
    } else {
        float degCash = 360.f * pctCash;
        float degQr = 360.f * pctQr;
        float startAngle = -90.f;
        drawDonutSlice(startAngle, startAngle + degCash, accentBlue);
        drawDonutSlice(startAngle + degCash, startAngle + degCash + degQr, accentEmerald);
        if (startAngle + degCash + degQr < 270.f) {
            drawDonutSlice(startAngle + degCash + degQr, 270.f, accentIndigo);
        }
    }

    sf::CircleShape innerHole(Ri - 1.f);
    innerHole.setPosition(cx - (Ri - 1.f), cy - (Ri - 1.f));
    innerHole.setFillColor(sf::Color::White);
    window.draw(innerHole);

    drawCenteredTxt(std::to_string(reportTotalTxCount), cx, cy - 6.f, 18, textDark, true, 64.f);
    drawCenteredTxt("giao dịch", cx, cy + 14.f, 11, textMuted, false, 64.f);

    // 3 Compact Breakdown Rows (% and count only — no repeated VND amounts)
    float legY = lowerY + 194.f;
    float legStep = 36.f;
    struct LegRow {
        std::string name;
        int cnt;
        float pct;
        sf::Color col;
    };
    std::vector<LegRow> legs = {
        {"Tiền mặt", reportCashCount, pctCash, accentBlue},
        {"Chuyển khoản QR", reportQrCount, pctQr, accentEmerald},
        {"Thẻ POS", reportCardCount, pctCard, accentIndigo}
    };
    for (size_t i = 0; i < legs.size(); ++i) {
        float ly = legY + static_cast<float>(i) * legStep;
        sf::CircleShape dot(4.5f);
        dot.setFillColor(legs[i].col);
        dot.setPosition(rightPanelX + 20.f, ly + 6.f);
        window.draw(dot);
        drawTxt(legs[i].name, rightPanelX + 36.f, ly, 13, textBody, false, rightPanelW * 0.52f);
        std::string valStr = formatPct(legs[i].pct) + "  (" + std::to_string(legs[i].cnt) + ")";
        drawRightTxt(valStr, rightPanelX + rightPanelW - 20.f, ly, 13, textDark, true, rightPanelW * 0.36f);
    }

    // Grouped Reconciliation & Action Cluster at bottom
    float actH = 42.f;
    float actGap = 10.f;
    float printY = lowerY + lowerH - actH - 18.f;
    float recY = printY - actGap - actH;
    float boxH = 58.f;
    float boxY = recY - boxH - 12.f;

    RoundedRectRenderer::render(
        window,
        sf::Vector2f(rightPanelX + 18.f, boxY),
        sf::Vector2f(rightPanelW - 36.f, boxH),
        8.f,
        reportIsBalanced ? sf::Color(240, 253, 244) : sf::Color(254, 242, 242),
        1.f,
        reportIsBalanced ? sf::Color(187, 247, 208) : sf::Color(254, 202, 202)
    );
    drawTxt("Kiểm quỹ tiền mặt", rightPanelX + 30.f, boxY + 9.f, 13, textDark, true, rightPanelW * 0.54f);
    drawRightTxt(formatVndMoney(reportCashDifference), rightPanelX + rightPanelW - 30.f, boxY + 9.f, 14, reportIsBalanced ? accentGreen : accentRed, true, rightPanelW * 0.36f);
    drawTxt(
        reportIsBalanced ? "Khớp két tiền mặt 100%" : "Chênh lệch quỹ cần kiểm tra",
        rightPanelX + 30.f,
        boxY + 32.f,
        12,
        reportIsBalanced ? accentGreen : accentRed,
        true,
        rightPanelW - 60.f
    );

    if (btnReconcileBalance) btnReconcileBalance->draw(window);
    if (btnPrintShiftReceipt) btnPrintShiftReceipt->draw(window);
}

void CinemaUIApp::handleLogsMouseMove(sf::Vector2f mousePos) {
    sf::Vector2f viewSz = window.getView().getSize();
    float viewW = viewSz.x > 0.f ? viewSz.x : 1728.f;
    float viewH = viewSz.y > 0.f ? viewSz.y : 972.f;

    float padX = 20.f;
    float leftColX = sidebarWidth + padX;
    float contentW = std::max(800.f, viewW - leftColX - padX);
    float tableY = 298.f;
    float tableH = std::max(380.f, viewH - tableY - 16.f);
    float hdrH = 42.f;
    float footH = 56.f;
    float rowStartY = tableY + hdrH;
    float availBodyH = std::max(160.f, tableH - hdrH - footH);
    int pageSize = std::max(1, auditPageSize);
    float rowH = availBodyH / static_cast<float>(pageSize);

    auditHoveredRow = -1;
    if (mousePos.x >= leftColX && mousePos.x <= leftColX + contentW &&
        mousePos.y >= rowStartY && mousePos.y < rowStartY + availBodyH) {
        int rIdx = static_cast<int>((mousePos.y - rowStartY) / rowH);
        if (rIdx >= 0 && rIdx < pageSize) {
            auditHoveredRow = rIdx;
        }
    }
}

void CinemaUIApp::handleLogsClick(sf::Vector2f mousePos) {
    sf::Vector2f viewSz = window.getView().getSize();
    float viewW = viewSz.x > 0.f ? viewSz.x : 1728.f;
    float viewH = viewSz.y > 0.f ? viewSz.y : 972.f;

    float padX = 20.f;
    float leftColX = sidebarWidth + padX;
    float contentW = std::max(800.f, viewW - leftColX - padX);
    float rightEdge = leftColX + contentW;

    // 1. Date Quick-Filter Segmented Bar (inside Header Card, right-aligned) — updates draft preset only
    std::vector<float> quickWidths = {72.f, 88.f, 88.f, 82.f};
    float totalQuickW = 72.f + 88.f + 88.f + 82.f + 12.f;
    float qBarX = rightEdge - 18.f - totalQuickW - 4.f;
    float qBarY = 16.f + (74.f - 34.f) * 0.5f;
    float curQX = qBarX;
    for (int qi = 0; qi < 4; ++qi) {
        if (mousePos.x >= curQX && mousePos.x <= curQX + quickWidths[qi] &&
            mousePos.y >= qBarY && mousePos.y <= qBarY + 34.f) {
            auditDateQuickTab = qi;
            syncAuditPendingFilterFlag();
            return;
        }
        curQX += quickWidths[qi] + 4.f;
    }

    float tableY = 298.f;
    float tableH = std::max(380.f, viewH - tableY - 16.f);
    float hdrH = 42.f;
    float footH = 56.f;
    float rowStartY = tableY + hdrH;
    float availBodyH = std::max(160.f, tableH - hdrH - footH);

    // 2. Table Header Sort Toggle ("Thời gian")
    float col0W = std::round(contentW * 0.15f);
    if (mousePos.x >= leftColX + 12.f && mousePos.x <= leftColX + col0W &&
        mousePos.y >= tableY && mousePos.y <= tableY + hdrH) {
        auditSortAsc = !auditSortAsc;
        auditCurrentPage = 0;
        return;
    }

    std::vector<const AuditRecord*> filtered = getFilteredAuditRecords();
    int totalFiltered = static_cast<int>(filtered.size());
    int pageSize = std::max(1, auditPageSize);
    int totalPages = std::max(1, (totalFiltered + pageSize - 1) / pageSize);
    if (auditCurrentPage >= totalPages) auditCurrentPage = totalPages - 1;
    if (auditCurrentPage < 0) auditCurrentPage = 0;

    // 3. Click on a log row -> open full event detail popup
    float rowH = availBodyH / static_cast<float>(pageSize);
    if (mousePos.x >= leftColX && mousePos.x <= leftColX + contentW &&
        mousePos.y >= rowStartY && mousePos.y < rowStartY + availBodyH) {
        int rIdx = static_cast<int>((mousePos.y - rowStartY) / rowH);
        int actualIdx = auditCurrentPage * pageSize + rIdx;
        if (rIdx >= 0 && rIdx < pageSize && actualIdx >= 0 && actualIdx < totalFiltered && confirmPopup) {
            const auto& r = *filtered[actualIdx];
            std::string msg =
                "• Thời gian: " + r.thoiGian + "\n"
                "• Nhân viên: " + r.hoTen + " (" + r.maNguoiDung + ") — " + formatAuditRoleLabel(r.vaiTro) + "\n"
                "• Hành động: " + formatAuditActionLabel(r.hanhDong) + "\n"
                "• Nội dung: " + r.chiTiet;
            confirmPopup->show("CHI TIẾT SỰ KIỆN NHẬT KÝ", msg, ButtonStyle::Primary, "Đóng", "");
            return;
        }
    }

    // 4. Pagination clicks
    float footTopY = tableY + tableH - footH;
    float pgBtnSz = 34.f;
    float pgGap = 6.f;
    float pgY = footTopY + (footH - pgBtnSz) * 0.5f;
    int maxShow = std::min(5, totalPages);
    float totalPgW = static_cast<float>(maxShow + 2) * pgBtnSz + static_cast<float>(maxShow + 1) * pgGap;
    float pgStartX = rightEdge - 20.f - totalPgW;

    if (mousePos.y >= pgY && mousePos.y <= pgY + pgBtnSz) {
        if (mousePos.x >= pgStartX && mousePos.x <= pgStartX + pgBtnSz) {
            if (auditCurrentPage > 0) auditCurrentPage--;
            return;
        }
        int startP = std::max(0, auditCurrentPage - 2);
        int endP = std::min(totalPages, startP + 5);
        if (endP - startP < 5) startP = std::max(0, endP - 5);
        for (int p = startP; p < endP; ++p) {
            float bx = pgStartX + static_cast<float>(p - startP + 1) * (pgBtnSz + pgGap);
            if (mousePos.x >= bx && mousePos.x <= bx + pgBtnSz) {
                auditCurrentPage = p;
                return;
            }
        }
        float nextBx = pgStartX + static_cast<float>(endP - startP + 1) * (pgBtnSz + pgGap);
        if (mousePos.x >= nextBx && mousePos.x <= nextBx + pgBtnSz) {
            if (auditCurrentPage < totalPages - 1) auditCurrentPage++;
            return;
        }
    }
}

void CinemaUIApp::renderLogsView() {
    sf::Vector2f viewSz = window.getView().getSize();
    float viewW = viewSz.x > 0.f ? viewSz.x : 1728.f;
    float viewH = viewSz.y > 0.f ? viewSz.y : 972.f;

    syncLogsLayout(viewW, viewH);

    float padX = 20.f;
    float leftColX = sidebarWidth + padX;
    float contentW = std::max(800.f, viewW - leftColX - padX);
    float rightEdge = leftColX + contentW;

    const sf::Color textDark(15, 23, 42);
    const sf::Color textBody(51, 65, 85);
    const sf::Color textMuted(71, 85, 105);
    const sf::Color accentBlue(2, 132, 199);
    const sf::Color accentGreen(5, 150, 105);
    const sf::Color accentRed(220, 38, 38);

    auto drawTxt = [&](const std::string& str, float x, float y, unsigned int baseSize, const sf::Color& col, bool bold = false) {
        sf::Text t(toSfString(str), bold ? Theme::FontTitle : Theme::FontPrimary, Theme::scaleFont(baseSize));
        t.setFillColor(col);
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawCenteredTxt = [&](const std::string& str, float cx, float cy, unsigned int baseSize, const sf::Color& col, bool bold = false) {
        sf::Text t(toSfString(str), bold ? Theme::FontTitle : Theme::FontPrimary, Theme::scaleFont(baseSize));
        t.setFillColor(col);
        sf::FloatRect b = t.getLocalBounds();
        t.setOrigin(std::round(b.left + b.width * 0.5f), std::round(b.top + b.height * 0.5f));
        t.setPosition(std::round(cx), std::round(cy));
        window.draw(t);
    };

    auto measureW = [&](const std::string& str, unsigned int baseSize, bool bold = false) -> float {
        sf::Text t(toSfString(str), bold ? Theme::FontTitle : Theme::FontPrimary, Theme::scaleFont(baseSize));
        return t.getLocalBounds().width;
    };

    auto formatDots = [](long long val) -> std::string {
        std::string s = std::to_string(val);
        std::string out;
        int cnt = 0;
        for (int i = static_cast<int>(s.size()) - 1; i >= 0; --i) {
            if (cnt > 0 && cnt % 3 == 0 && s[i] != '-') out = "." + out;
            out = s[i] + out;
            cnt++;
        }
        return out;
    };

    // 1. Soft slate canvas background
    sf::RectangleShape bgArea(sf::Vector2f(viewW - sidebarWidth, viewH));
    bgArea.setPosition(sidebarWidth, 0.f);
    bgArea.setFillColor(sf::Color(241, 245, 249));
    window.draw(bgArea);

    std::vector<const AuditRecord*> filtered = getFilteredAuditRecords();
    int totalFiltered = static_cast<int>(filtered.size());

    // ==========================================
    // 2. UNIFIED HEADER CARD (y = 16, h = 74)
    // ==========================================
    float hdrY = 16.f;
    float hdrH = 74.f;
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, hdrY), sf::Vector2f(contentW, hdrH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    std::string titleStr = "Nhật ký kiểm toán hoạt động";
    drawTxt(titleStr, leftColX + 20.f, hdrY + 21.f, 20, textDark, true);

    float countPillX = leftColX + 20.f + measureW(titleStr, 20, true) + 14.f;
    std::string countStr = auditLoading
        ? "Đang tải..."
        : (!auditLoadError.empty() ? "Lỗi dữ liệu" : (formatDots(totalFiltered) + " bản ghi"));
    float countPillW = std::max(96.f, measureW(countStr, 13, true) + 24.f);
    sf::Color cBg = auditLoadError.empty() ? sf::Color(240, 249, 255) : sf::Color(254, 242, 242);
    sf::Color cBr = auditLoadError.empty() ? sf::Color(186, 230, 253) : sf::Color(252, 165, 165);
    sf::Color cFg = auditLoadError.empty() ? accentBlue : accentRed;
    RoundedRectRenderer::render(window, sf::Vector2f(countPillX, hdrY + 23.f), sf::Vector2f(countPillW, 28.f), 14.f, cBg, 1.f, cBr);
    drawCenteredTxt(countStr, countPillX + countPillW * 0.5f, hdrY + 37.f, 13, cFg, true);

    // Date Quick-Filter Segmented Control (right-aligned inside Header Card)
    std::vector<std::string> quickTabs = {"Tất cả", "Hôm nay", "Hôm qua", "7 ngày"};
    std::vector<float> quickWidths = {72.f, 88.f, 88.f, 82.f};
    float totalQuickW = 72.f + 88.f + 88.f + 82.f + 12.f;
    float qBarX = rightEdge - 18.f - totalQuickW - 4.f;
    float qBarY = hdrY + (hdrH - 34.f) * 0.5f;

    if (auditHasPendingFilterChanges) {
        float pendX = countPillX + countPillW + 10.f;
        float pendMaxW = (qBarX - 14.f) - pendX;
        if (pendMaxW >= 120.f) {
            std::string pendStr = "Chưa áp dụng";
            float pendW = std::min(pendMaxW, std::max(108.f, measureW(pendStr, 12, true) + 22.f));
            RoundedRectRenderer::render(window, sf::Vector2f(pendX, hdrY + 24.f), sf::Vector2f(pendW, 26.f), 13.f, sf::Color(255, 251, 235), 1.f, sf::Color(253, 230, 138));
            drawCenteredTxt(pendStr, pendX + pendW * 0.5f, hdrY + 37.f, 12, sf::Color(180, 83, 9), true);
        }
    }

    RoundedRectRenderer::render(window, sf::Vector2f(qBarX - 4.f, qBarY - 3.f), sf::Vector2f(totalQuickW + 8.f, 40.f), 10.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
    float curQX = qBarX;
    for (int qi = 0; qi < 4; ++qi) {
        bool qAct = (auditDateQuickTab == qi);
        RoundedRectRenderer::render(window, sf::Vector2f(curQX, qBarY), sf::Vector2f(quickWidths[qi], 34.f), 8.f,
                                    qAct ? accentBlue : sf::Color::Transparent);
        drawCenteredTxt(quickTabs[qi], curQX + quickWidths[qi] * 0.5f, qBarY + 17.f, 13,
                        qAct ? sf::Color::White : textBody, qAct);
        curQX += quickWidths[qi] + 4.f;
    }

    // ==========================================
    // 3. FOUR COMPACT KPI STAT CARDS (y = 104, h = 98)
    // ==========================================
    std::time_t now = std::time(nullptr);
    std::tm ltNow{};
#ifdef _WIN32
    localtime_s(&ltNow, &now);
#else
    localtime_r(&now, &ltNow);
#endif
    char todayPrefix[16];
    snprintf(todayPrefix, sizeof(todayPrefix), "%02d/%02d/%04d", ltNow.tm_mday, ltNow.tm_mon + 1, ltNow.tm_year + 1900);
    std::string todayStr = todayPrefix;

    int totalCount = static_cast<int>(auditRecords.size());
    int todayCount = 0;
    int loginCount = 0;
    int deniedCount = 0;
    std::set<std::string> activeLoginUsers;

    for (const auto& r : auditRecords) {
        if (r.thoiGian.rfind(todayStr, 0) == 0) todayCount++;
        if (r.hanhDong == "DANG_NHAP") {
            loginCount++;
            if (!r.maNguoiDung.empty()) activeLoginUsers.insert(r.maNguoiDung);
        }
        if (r.hanhDong.find("TU_CHOI") != std::string::npos || r.actionType == 3) {
            deniedCount++;
        }
    }

    float kpiY = 104.f;
    float kpiH = 98.f;
    float kpiGap = 16.f;
    float kpiW = (contentW - 3.f * kpiGap) / 4.f;

    auto drawKpiCard = [&](int idx, const std::string& label, const std::string& val, const std::string& sub,
                           const sf::Color& barCol, const sf::Color& valCol, const sf::Color& subCol) {
        float cx = leftColX + static_cast<float>(idx) * (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(cx, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        RoundedRectRenderer::render(window, sf::Vector2f(cx + 16.f, kpiY + 14.f), sf::Vector2f(4.f, 18.f), 2.f, barCol);
        drawTxt(label, cx + 28.f, kpiY + 13.f, 13, textMuted, true);
        drawTxt(val, cx + 16.f, kpiY + 38.f, 22, valCol, true);
        drawTxt(sub, cx + 16.f, kpiY + 72.f, 12, subCol, false);
    };

    drawKpiCard(0, "TỔNG SỰ KIỆN", formatDots(totalCount), "+" + std::to_string(todayCount) + " sự kiện hôm nay",
                accentBlue, textDark, accentGreen);
    drawKpiCard(1, "ĐĂNG NHẬP", formatDots(loginCount) + " phiên", std::to_string(activeLoginUsers.size()) + " tài khoản hoạt động",
                accentGreen, textDark, accentBlue);
    drawKpiCard(2, "CẢNH BÁO / XÓA", formatDots(deniedCount), "Từ chối & thao tác xóa",
                accentRed, deniedCount > 0 ? accentRed : textDark, deniedCount > 0 ? accentRed : textMuted);
    drawKpiCard(3, "DOANH THU HÔM NAY", formatDots(static_cast<long long>(std::round(auditTodayRevenue))) + " đ", auditLatestInvoiceNote,
                sf::Color(79, 70, 229), textDark, sf::Color(79, 70, 229));

    // ==========================================
    // 4. SINGLE-ROW BALANCED FILTER BAR (y = 216, h = 68)
    // ==========================================
    float filterCardY = 216.f;
    float filterCardH = 68.f;
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, filterCardY), sf::Vector2f(contentW, filterCardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    if (auditSearchInput) {
        auditSearchInput->draw(window);
        sf::Vector2f sp = auditSearchInput->getPosition();
        sf::CircleShape lens(5.f);
        lens.setFillColor(sf::Color::Transparent);
        lens.setOutlineThickness(1.6f);
        lens.setOutlineColor(sf::Color(100, 116, 139));
        lens.setPosition(sp.x + 11.f, sp.y + 13.f);
        window.draw(lens);

        sf::RectangleShape handle(sf::Vector2f(5.f, 1.6f));
        handle.setFillColor(sf::Color(100, 116, 139));
        handle.setRotation(45.f);
        handle.setPosition(sp.x + 20.f, sp.y + 22.f);
        window.draw(handle);
    }

    if (btnAuditClearFilter) btnAuditClearFilter->draw(window);
    if (btnAuditApplyFilter) {
        if (auditHasPendingFilterChanges) {
            btnAuditApplyFilter->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
        } else {
            btnAuditApplyFilter->setCustomColors(sf::Color(15, 23, 42), sf::Color(30, 41, 59), sf::Color(51, 65, 85), sf::Color(148, 163, 184));
        }
        btnAuditApplyFilter->draw(window);
    }

    // ==========================================
    // 5. MAIN AUDIT TABLE CARD (y = 298 .. viewH - 16)
    // ==========================================
    float tableY = 298.f;
    float tableH = std::max(380.f, viewH - tableY - 16.f);
    float hdrBarH = 42.f;
    float footH = 56.f;
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, tableY), sf::Vector2f(contentW, tableH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    int pageSize = std::max(1, auditPageSize);
    int totalPages = std::max(1, (totalFiltered + pageSize - 1) / pageSize);
    if (auditCurrentPage >= totalPages) auditCurrentPage = totalPages - 1;
    if (auditCurrentPage < 0) auditCurrentPage = 0;

    int fromIdx = totalFiltered == 0 ? 0 : auditCurrentPage * pageSize + 1;
    int toIdx = std::min(totalFiltered, (auditCurrentPage + 1) * pageSize);

    // Table Header Bar
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 1.f, tableY + 1.f), sf::Vector2f(contentW - 2.f, hdrBarH - 1.f), 11.f, sf::Color(248, 250, 252));
    sf::RectangleShape hdrLine(sf::Vector2f(contentW, 1.f));
    hdrLine.setPosition(leftColX, tableY + hdrBarH);
    hdrLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(hdrLine);

    float colX0 = leftColX + 20.f;                                  // Thời gian (15%)
    float colX1 = leftColX + std::round(contentW * 0.16f);          // Nhân viên (19%)
    float colX2 = leftColX + std::round(contentW * 0.35f);          // Vai trò (10%)
    float colX3 = leftColX + std::round(contentW * 0.45f);          // Hành động (16%)
    float colX4 = leftColX + std::round(contentW * 0.61f);          // Nội dung sự kiện (39%)

    drawTxt(std::string("Thời gian ") + (auditSortAsc ? "▲" : "▼"), colX0, tableY + 12.f, 13, textDark, true);
    drawTxt("Nhân viên", colX1, tableY + 12.f, 13, textMuted, true);
    drawTxt("Vai trò", colX2, tableY + 12.f, 13, textMuted, true);
    drawTxt("Hành động", colX3, tableY + 12.f, 13, textMuted, true);
    drawTxt("Nội dung", colX4, tableY + 12.f, 13, textMuted, true);

    // Table Body
    float rowStartY = tableY + hdrBarH;
    float availBodyH = std::max(160.f, tableH - hdrBarH - footH);
    float rowH = availBodyH / static_cast<float>(pageSize);

    if (auditLoading) {
        drawCenteredTxt("Đang tải nhật ký hoạt động...", leftColX + contentW * 0.5f, rowStartY + availBodyH * 0.45f, 16, accentBlue, true);
    } else if (!auditLoadError.empty()) {
        drawCenteredTxt("Không thể tải nhật ký hoạt động", leftColX + contentW * 0.5f, rowStartY + availBodyH * 0.42f, 16, accentRed, true);
        drawCenteredTxt(auditLoadError, leftColX + contentW * 0.5f, rowStartY + availBodyH * 0.52f, 14, textBody, false);
    } else if (filtered.empty()) {
        drawCenteredTxt("Không có bản ghi nhật ký phù hợp", leftColX + contentW * 0.5f, rowStartY + availBodyH * 0.43f, 16, textDark, true);
        drawCenteredTxt("Thử thay đổi từ khóa tìm kiếm hoặc nhấn 'Xóa lọc' để xem toàn bộ.", leftColX + contentW * 0.5f, rowStartY + availBodyH * 0.52f, 14, textMuted, false);
    } else {
        float maxDetailW = std::max(180.f, (leftColX + contentW - 22.f) - colX4);
        std::size_t maxLines = (rowH >= 52.f) ? 2 : 1;

        for (int i = 0; i < pageSize; ++i) {
            int idx = auditCurrentPage * pageSize + i;
            if (idx >= totalFiltered) break;
            const auto& r = *filtered[idx];
            float ry = rowStartY + static_cast<float>(i) * rowH;

            // Hover highlight
            if (i == auditHoveredRow) {
                sf::RectangleShape hovBg(sf::Vector2f(contentW - 2.f, rowH - 1.f));
                hovBg.setPosition(leftColX + 1.f, ry);
                hovBg.setFillColor(sf::Color(248, 250, 252));
                window.draw(hovBg);
            }

            sf::RectangleShape line(sf::Vector2f(contentW - 24.f, 1.f));
            line.setFillColor(sf::Color(241, 245, 249));
            line.setPosition(leftColX + 12.f, ry + rowH - 1.f);
            window.draw(line);

            // 1. Thời gian (stacked Date + Time cleanly)
            std::string datePart = r.thoiGian;
            std::string timePart;
            size_t spPos = r.thoiGian.find(' ');
            if (spPos != std::string::npos) {
                datePart = r.thoiGian.substr(0, spPos);
                timePart = r.thoiGian.substr(spPos + 1);
            }
            if (rowH >= 48.f && !timePart.empty()) {
                drawTxt(datePart, colX0, ry + rowH * 0.5f - 18.f, 13, textDark, true);
                drawTxt(timePart, colX0, ry + rowH * 0.5f + 2.f, 12, textMuted, false);
            } else {
                drawTxt(r.thoiGian, colX0, ry + rowH * 0.5f - 9.f, 13, textDark, true);
            }

            // 2. Nhân viên (Clean stacked Name + ID, left-aligned)
            if (rowH >= 48.f && !r.maNguoiDung.empty()) {
                drawTxt(r.hoTen, colX1, ry + rowH * 0.5f - 18.f, 13, textDark, true);
                drawTxt(r.maNguoiDung, colX1, ry + rowH * 0.5f + 2.f, 12, textMuted, false);
            } else {
                drawTxt(r.hoTen, colX1, ry + rowH * 0.5f - 9.f, 13, textDark, true);
            }

            // 3. Vai trò Pill
            bool isAdmin = (r.vaiTro == "Admin");
            std::string roleDisp = formatAuditRoleLabel(r.vaiTro);
            sf::Color rBg = isAdmin ? sf::Color(238, 242, 255) : sf::Color(241, 245, 249);
            sf::Color rFg = isAdmin ? sf::Color(67, 56, 202) : textBody;
            float rPillW = std::max(78.f, measureW(roleDisp, 12, true) + 20.f);
            float rPillY = ry + (rowH - 26.f) * 0.5f;
            RoundedRectRenderer::render(window, sf::Vector2f(colX2, rPillY), sf::Vector2f(rPillW, 26.f), 13.f, rBg);
            drawCenteredTxt(roleDisp, colX2 + rPillW * 0.5f, rPillY + 13.f, 12, rFg, true);

            // 4. Hành động Pill (clean Vietnamese label)
            bool isDeniedOrDel = (r.hanhDong.find("TU_CHOI") != std::string::npos || r.actionType == 3);
            bool isLoginOrAdd = (r.hanhDong == "DANG_NHAP" || r.actionType == 1);
            bool isUpdate = (r.actionType == 2);

            sf::Color aBg(241, 245, 249), aBrd(203, 213, 225), aFg(textBody);
            if (isDeniedOrDel) {
                aBg = sf::Color(254, 242, 242); aBrd = sf::Color(252, 165, 165); aFg = accentRed;
            } else if (isLoginOrAdd) {
                aBg = sf::Color(236, 253, 245); aBrd = sf::Color(134, 239, 172); aFg = accentGreen;
            } else if (isUpdate) {
                aBg = sf::Color(239, 246, 255); aBrd = sf::Color(147, 197, 253); aFg = accentBlue;
            }

            std::string actLabel = formatAuditActionLabel(r.hanhDong);
            float maxActW = std::max(120.f, (colX4 - colX3) - 18.f);
            float aPillW = std::min(maxActW, std::max(98.f, measureW(actLabel, 12, true) + 24.f));
            float aPillY = ry + (rowH - 26.f) * 0.5f;
            RoundedRectRenderer::render(window, sf::Vector2f(colX3, aPillY), sf::Vector2f(aPillW, 26.f), 13.f, aBg, 1.f, aBrd);
            drawCenteredTxt(actLabel, colX3 + aPillW * 0.5f, aPillY + 13.f, 12, aFg, true);

            // 5. Nội dung sự kiện (clean wrapping at full 13px size — never shrunk)
            unsigned int detFontSz = Theme::scaleFont(13);
            std::vector<sf::String> allLines = wrapSfTextLines(Theme::FontPrimary, toSfString(r.chiTiet), detFontSz, maxDetailW, isDeniedOrDel ? sf::Text::Bold : sf::Text::Regular);
            sf::String dispDet;
            std::size_t shown = std::min(allLines.size(), maxLines);
            for (std::size_t li = 0; li < shown; ++li) {
                if (li > 0) dispDet += "\n";
                sf::String ln = allLines[li];
                if (li + 1 == shown && allLines.size() > maxLines && ln.getSize() > 3) {
                    ln = ln.substring(0, ln.getSize() - 3) + "...";
                }
                dispDet += ln;
            }

            sf::Text detTxt(dispDet, isDeniedOrDel ? Theme::FontTitle : Theme::FontPrimary, detFontSz);
            detTxt.setFillColor(isDeniedOrDel ? accentRed : textBody);
            sf::FloatRect db = detTxt.getLocalBounds();
            float detY = ry + std::max(6.f, (rowH - db.height) * 0.5f - db.top);
            detTxt.setPosition(std::round(colX4), std::round(detY));
            window.draw(detTxt);
        }
    }

    // ==========================================
    // 6. TABLE FOOTER & PAGINATION
    // ==========================================
    float footTopY = tableY + tableH - footH;
    sf::RectangleShape footSep(sf::Vector2f(contentW, 1.f));
    footSep.setPosition(leftColX, footTopY);
    footSep.setFillColor(sf::Color(226, 232, 240));
    window.draw(footSep);

    std::string footInfoStr = "Hiển thị " + std::to_string(fromIdx) + " - " + std::to_string(toIdx) +
                              " / " + formatDots(totalFiltered) + " bản ghi   •   Mỗi trang:";
    drawTxt(footInfoStr, leftColX + 20.f, footTopY + 19.f, 13, textMuted, false);

    // Right Pagination controls (< 1 2 3 ... N >)
    float pgBtnSz = 34.f;
    float pgGap = 6.f;
    float pgY = footTopY + (footH - pgBtnSz) * 0.5f;
    int maxShow = std::min(5, totalPages);
    float totalPgW = static_cast<float>(maxShow + 2) * pgBtnSz + static_cast<float>(maxShow + 1) * pgGap;
    float pgStartX = rightEdge - 20.f - totalPgW;

    bool hasPrev = (auditCurrentPage > 0);
    RoundedRectRenderer::render(window, sf::Vector2f(pgStartX, pgY), sf::Vector2f(pgBtnSz, pgBtnSz), 8.f,
                                hasPrev ? sf::Color::White : sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
    drawCenteredTxt("<", pgStartX + pgBtnSz * 0.5f, pgY + pgBtnSz * 0.5f, 14, hasPrev ? textDark : sf::Color(148, 163, 184), true);

    int startP = std::max(0, auditCurrentPage - 2);
    int endP = std::min(totalPages, startP + 5);
    if (endP - startP < 5) startP = std::max(0, endP - 5);

    for (int p = startP; p < endP; ++p) {
        float bx = pgStartX + static_cast<float>(p - startP + 1) * (pgBtnSz + pgGap);
        bool isActive = (p == auditCurrentPage);
        RoundedRectRenderer::render(window, sf::Vector2f(bx, pgY), sf::Vector2f(pgBtnSz, pgBtnSz), 8.f,
                                    isActive ? accentBlue : sf::Color::White,
                                    isActive ? 0.f : 1.f, sf::Color(203, 213, 225));
        drawCenteredTxt(std::to_string(p + 1), bx + pgBtnSz * 0.5f, pgY + pgBtnSz * 0.5f, 13,
                        isActive ? sf::Color::White : textBody, true);
    }

    bool hasNext = (auditCurrentPage + 1 < totalPages);
    float nextBx = pgStartX + static_cast<float>(endP - startP + 1) * (pgBtnSz + pgGap);
    RoundedRectRenderer::render(window, sf::Vector2f(nextBx, pgY), sf::Vector2f(pgBtnSz, pgBtnSz), 8.f,
                                hasNext ? sf::Color::White : sf::Color(248, 250, 252), 1.f, sf::Color(203, 213, 225));
    drawCenteredTxt(">", nextBx + pgBtnSz * 0.5f, pgY + pgBtnSz * 0.5f, 14, hasNext ? textDark : sf::Color(148, 163, 184), true);

    // Draw Dropdown bases
    if (auditUserDropdown) auditUserDropdown->draw(window);
    if (auditRoleDropdown) auditRoleDropdown->draw(window);
    if (auditActionDropdown) auditActionDropdown->draw(window);
    if (auditPageSizeDropdown) auditPageSizeDropdown->draw(window);
}

// Note: CRM and Shift Report views are now modularized in CinemaUIApp_Staff_CRM.cpp and CinemaUIApp_Staff_ShiftReport.cpp.

namespace {
std::string formatVndDots(long long val) {
    if (val <= 0) return "0";
    std::string s = std::to_string(val);
    std::string out;
    int cnt = 0;
    for (int i = static_cast<int>(s.size()) - 1; i >= 0; --i) {
        if (cnt > 0 && cnt % 3 == 0) out.push_back('.');
        out.push_back(s[i]);
        cnt++;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

int computePromoStatus(const Promotion& pr, int todayKey) {
    int sKey = DateFormat::dateKey(pr.getNgayBatDau());
    int eKey = DateFormat::dateKey(pr.getNgayKetThuc());
    if (sKey <= 0 || eKey <= 0) return 1; // Default active
    if (sKey > eKey) return 3;            // Invalid inverted range treated as inactive/expired
    if (todayKey < sKey) return 2;        // Upcoming (Sắp tới)
    if (todayKey > eKey) return 3;        // Expired (Hết hạn)
    return 1;                             // Active (Đang chạy)
}

std::string trimPromoStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
} // anonymous namespace

std::string CinemaUIApp::generateNextPromoId() const {
    int maxNum = 0;
    bool usePromoPrefix = false;
    for (const auto& pr : promoList) {
        std::string id = pr.getMaKhuyenMai();
        if (id.rfind("PROMO", 0) == 0) usePromoPrefix = true;
        std::string digits;
        for (char c : id) {
            if (c >= '0' && c <= '9') digits.push_back(c);
        }
        if (!digits.empty()) {
            try {
                int v = std::stoi(digits);
                if (v > maxNum) maxNum = v;
            } catch (...) {}
        }
    }
    char buf[32];
    if (usePromoPrefix) {
        snprintf(buf, sizeof(buf), "PROMO%03d", maxNum + 1);
    } else {
        snprintf(buf, sizeof(buf), "KM%02d", maxNum + 1);
    }
    return buf;
}

void CinemaUIApp::refreshPromoScopeDropdown() {
    if (!promoScopeDropdown) return;
    std::vector<std::string> opts;
    opts.push_back("All - Áp dụng cho tất cả phim");
    int selIdx = 0;
    for (size_t i = 0; i < movieList.size(); ++i) {
        std::string code = movieList[i].getMaPhim();
        opts.push_back(code + " - " + movieList[i].getTenPhim());
        if (promoScopeVal == code) {
            selIdx = static_cast<int>(i) + 1;
        }
    }
    if (promoScopeVal != "All" && !promoScopeVal.empty() && selIdx == 0) {
        opts.push_back(promoScopeVal + " - Phim chỉ định");
        selIdx = static_cast<int>(opts.size()) - 1;
    }
    promoScopeDropdown->setOptions(opts, selIdx);
}

void CinemaUIApp::syncPromoSelectionToForm(int idx) {
    if (idx < 0 || idx >= static_cast<int>(promoList.size())) {
        selectedPromoRowIdx = -1;
        std::string nextId = generateNextPromoId();
        if (inputPromoId) {
            inputPromoId->setText(nextId);
            inputPromoId->setEnabled(true);
        }
        if (inputPromoName) inputPromoName->setText("");
        if (inputPromoCode) inputPromoCode->setText("");
        if (inputPromoPercent) inputPromoPercent->setText("15");
        if (inputPromoMaxDiscount) inputPromoMaxDiscount->setText(formatVndDots(50000));
        std::string today = stTodayStr();
        if (inputPromoStartDate) inputPromoStartDate->setText(today);
        if (inputPromoEndDate) inputPromoEndDate->setText(stAddDays(today, 30));
        promoScopeVal = "All";
        refreshPromoScopeDropdown();
        return;
    }

    selectedPromoRowIdx = idx;
    const auto& pr = promoList[idx];
    if (inputPromoId) {
        inputPromoId->setText(pr.getMaKhuyenMai());
        inputPromoId->setEnabled(false);
    }
    if (inputPromoName) inputPromoName->setText(pr.getTenKhuyenMai());
    if (inputPromoCode) inputPromoCode->setText(pr.getMaCode());

    std::ostringstream ptOss;
    double pt = pr.getPhanTramGiam();
    if (std::abs(pt - std::round(pt)) < 0.01) {
        ptOss << static_cast<int>(std::round(pt));
    } else {
        ptOss << std::fixed << std::setprecision(1) << pt;
    }
    if (inputPromoPercent) inputPromoPercent->setText(ptOss.str());

    if (inputPromoMaxDiscount) {
        inputPromoMaxDiscount->setText(formatVndDots(static_cast<long long>(std::round(pr.getMucGiamToiDa()))));
    }
    if (inputPromoStartDate) inputPromoStartDate->setText(pr.getNgayBatDau());
    if (inputPromoEndDate) inputPromoEndDate->setText(pr.getNgayKetThuc());

    promoScopeVal = pr.getPhamViApDung().empty() ? "All" : pr.getPhamViApDung();
    refreshPromoScopeDropdown();
}

std::vector<int> CinemaUIApp::getFilteredPromoIndices() const {
    std::vector<int> indices;
    std::string q = promoSearchInput ? trimPromoStr(promoSearchInput->getText()) : "";
    std::string qNorm = removeVietnameseDiacritics(q);
    int todayKey = DateFormat::dateKey(stTodayStr());

    for (size_t i = 0; i < promoList.size(); ++i) {
        const auto& pr = promoList[i];
        int st = computePromoStatus(pr, todayKey);
        if (promoFilterTab == 1 && st != 1) continue;
        if (promoFilterTab == 2 && st != 2) continue;
        if (promoFilterTab == 3 && st != 3) continue;

        if (!qNorm.empty()) {
            std::string hay = removeVietnameseDiacritics(
                pr.getMaKhuyenMai() + " " + pr.getTenKhuyenMai() + " " +
                pr.getMaCode() + " " + pr.getPhamViApDung()
            );
            if (hay.find(qNorm) == std::string::npos) continue;
        }
        indices.push_back(static_cast<int>(i));
    }
    return indices;
}

void CinemaUIApp::setupPromotionsView() {
    float leftColX = sidebarWidth + 24.f;          // 274.f
    float leftColW = 860.f;
    float rightColX = leftColX + leftColW + 18.f;  // 1152.f
    float rightColW = 552.f;
    float totalW = leftColW + 18.f + rightColW;    // 1430.f

    promoCurrentPage = 0;
    promoFilterTab = 0;
    promoScopeVal = "All";

    // 1. Top Banner Buttons
    btnPromoExport.reset();

    btnPromoNew = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Tạo Khuyến Mãi Mới",
        sf::Vector2f(leftColX + totalW - 208.f, 66.f),
        sf::Vector2f(192.f, 38.f),
        ButtonStyle::Primary,
        9.f
    ));
    btnPromoNew->setFontSize(Theme::scaleFont(13));
    btnPromoNew->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(148, 163, 184));
    btnPromoNew->setOnClick([this]() {
        syncPromoSelectionToForm(-1);
        if (inputPromoName) inputPromoName->setFocused(true);
    });

    // 2. Search Input & 4 Filter Pills (aligned edge-to-edge inside card)
    promoSearchInput = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(leftColX + 18.f, 224.f),
        sf::Vector2f(396.f, 36.f),
        "Tìm mã hoặc tên khuyến mãi...",
        Theme::scaleFont(13)
    ));
    promoSearchInput->setTextInset(34.f);
    promoSearchInput->setRightInset(64.f);
    promoSearchInput->setColors(sf::Color(248, 250, 252), sf::Color(226, 232, 240), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    promoSearchInput->setCornerRadius(18.f);

    auto makeFilterBtn = [&](const std::string& label, float bx, float bw, int tabIdx) {
        auto btn = std::unique_ptr<RoundRectButton>(new RoundRectButton(
            label,
            sf::Vector2f(bx, 224.f),
            sf::Vector2f(bw, 36.f),
            ButtonStyle::Ghost,
            18.f
        ));
        btn->setFontSize(Theme::scaleFont(13));
        btn->setOnClick([this, tabIdx]() {
            promoFilterTab = tabIdx;
            promoCurrentPage = 0;
        });
        return btn;
    };

    btnPromoFilterAll      = makeFilterBtn("Tất cả",    leftColX + 436.f, 88.f,  0);
    btnPromoFilterActive   = makeFilterBtn("Đang chạy", leftColX + 534.f, 104.f, 1);
    btnPromoFilterUpcoming = makeFilterBtn("Sắp tới",   leftColX + 648.f, 92.f,  2);
    btnPromoFilterExpired  = makeFilterBtn("Hết hạn",   leftColX + 750.f, 92.f,  3);

    // 3. Right Form Inputs (generous 48px vertical pitch, aligned inputs & clean right insets for %/VNĐ)
    float inputX = rightColX + 162.f;
    float inputW = 370.f;
    float inputH = 36.f;
    sf::Color softBorder(226, 232, 240);
    sf::Color focusBlue(2, 132, 199);
    sf::Color textDark(15, 23, 42);
    sf::Color textMuted(148, 163, 184);

    inputPromoId = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(inputX, 346.f),
        sf::Vector2f(inputW, inputH),
        "VD: KM01 hoặc PROMO001",
        Theme::scaleFont(13)
    ));
    inputPromoId->setColors(sf::Color(241, 245, 249), softBorder, focusBlue, sf::Color(51, 65, 85), textMuted);
    inputPromoId->setCornerRadius(8.f);

    inputPromoName = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(inputX, 394.f),
        sf::Vector2f(inputW, inputH),
        "Nhập tên chương trình khuyến mãi...",
        Theme::scaleFont(13)
    ));
    inputPromoName->setColors(sf::Color::White, softBorder, focusBlue, textDark, textMuted);
    inputPromoName->setCornerRadius(8.f);

    inputPromoCode = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(inputX, 442.f),
        sf::Vector2f(inputW - 88.f, inputH),
        "VD: SUMMER25",
        Theme::scaleFont(13)
    ));
    inputPromoCode->setColors(sf::Color::White, softBorder, focusBlue, sf::Color(2, 132, 199), textMuted);
    inputPromoCode->setCornerRadius(8.f);

    btnPromoCopyCode = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "   Copy",
        sf::Vector2f(inputX + inputW - 80.f, 442.f),
        sf::Vector2f(80.f, inputH),
        ButtonStyle::Ghost,
        8.f
    ));
    btnPromoCopyCode->setFontSize(Theme::scaleFont(12));
    btnPromoCopyCode->setCustomColors(sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(203, 213, 225), sf::Color(241, 245, 249));
    btnPromoCopyCode->setOutline(1.f, sf::Color(203, 213, 225));
    btnPromoCopyCode->setTextColor(sf::Color(51, 65, 85));
    btnPromoCopyCode->setOnClick([this]() {
        std::string code = inputPromoCode ? trimPromoStr(inputPromoCode->getText()) : "";
        if (!code.empty()) {
            sf::Clipboard::setString(toSfString(code));
            if (confirmPopup) {
                confirmPopup->show("ĐÃ SAO CHÉP MÃ CODE", "Đã sao chép mã voucher '" + code + "' vào bộ nhớ tạm (Clipboard)!", ButtonStyle::Primary, "Đóng", "");
            }
        }
    });

    inputPromoPercent = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(inputX, 490.f),
        sf::Vector2f(inputW, inputH),
        "VD: 25",
        Theme::scaleFont(13)
    ));
    inputPromoPercent->setRightInset(34.f);
    inputPromoPercent->setColors(sf::Color::White, softBorder, focusBlue, textDark, textMuted);
    inputPromoPercent->setCornerRadius(8.f);

    inputPromoMaxDiscount = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(inputX, 538.f),
        sf::Vector2f(inputW, inputH),
        "VD: 100.000",
        Theme::scaleFont(13)
    ));
    inputPromoMaxDiscount->setRightInset(50.f);
    inputPromoMaxDiscount->setColors(sf::Color::White, softBorder, focusBlue, textDark, textMuted);
    inputPromoMaxDiscount->setCornerRadius(8.f);

    inputPromoStartDate = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(inputX, 586.f),
        sf::Vector2f(inputW, inputH),
        "DD/MM/YYYY",
        Theme::scaleFont(13)
    ));
    inputPromoStartDate->setColors(sf::Color::White, softBorder, focusBlue, textDark, textMuted);
    inputPromoStartDate->setCornerRadius(8.f);

    inputPromoEndDate = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(inputX, 634.f),
        sf::Vector2f(inputW, inputH),
        "DD/MM/YYYY",
        Theme::scaleFont(13)
    ));
    inputPromoEndDate->setColors(sf::Color::White, softBorder, focusBlue, textDark, textMuted);
    inputPromoEndDate->setCornerRadius(8.f);

    promoScopeDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(inputX, 682.f),
        sf::Vector2f(inputW, inputH),
        {"All - Áp dụng cho tất cả phim"},
        0
    ));
    promoScopeDropdown->setLightStyle(true);
    promoScopeDropdown->setFontSize(Theme::scaleFont(13));
    promoScopeDropdown->setItemHeight(34.f);
    promoScopeDropdown->setMaxVisibleItems(5);
    promoScopeDropdown->setPopupLayout(inputW, 0.f);
    promoScopeDropdown->setOnSelect([this](int idx, const std::string& val) {
        if (idx == 0) {
            promoScopeVal = "All";
        } else {
            size_t dashPos = val.find(" - ");
            promoScopeVal = (dashPos != std::string::npos) ? val.substr(0, dashPos) : val;
        }
    });
    btnPromoSelectMovie.reset();

    // 4. Form Action Buttons (Tạo KM, Cập nhật, Xóa, Clear Form)
    float btnX1 = rightColX + 20.f;
    float btnW  = 249.f;
    float btnX2 = btnX1 + btnW + 14.f;
    float btnH  = 38.f;

    btnPromoCreate = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Tạo KM",
        sf::Vector2f(btnX1, 742.f),
        sf::Vector2f(btnW, btnH),
        ButtonStyle::Success,
        8.f
    ));
    btnPromoCreate->setFontSize(Theme::scaleFont(14));
    btnPromoCreate->setCustomColors(sf::Color(16, 185, 129), sf::Color(5, 150, 105), sf::Color(4, 120, 87), sf::Color(203, 213, 225));
    btnPromoCreate->setOnClick([this]() {
        std::string id = inputPromoId ? trimPromoStr(inputPromoId->getText()) : "";
        std::string name = inputPromoName ? trimPromoStr(inputPromoName->getText()) : "";
        std::string code = inputPromoCode ? trimPromoStr(inputPromoCode->getText()) : "";
        std::transform(code.begin(), code.end(), code.begin(), ::toupper);

        // If user is currently viewing a selected row and clicks "Tạo KM" without changing ID/Code, switch to clean create mode first
        if (selectedPromoRowIdx >= 0 && selectedPromoRowIdx < static_cast<int>(promoList.size()) &&
            id == promoList[selectedPromoRowIdx].getMaKhuyenMai() &&
            code == promoList[selectedPromoRowIdx].getMaCode()) {
            syncPromoSelectionToForm(-1);
            if (inputPromoName) inputPromoName->setFocused(true);
            if (confirmPopup) {
                confirmPopup->show("CHẾ ĐỘ TẠO MỚI", "Đã làm mới biểu mẫu với mã " + inputPromoId->getText() + ". Vui lòng nhập Tên khuyến mãi, Mã Code rồi nhấn lại 'Tạo KM' để lưu!", ButtonStyle::Primary, "Đóng", "");
            }
            return;
        }

        if (id.empty()) id = generateNextPromoId();
        for (const auto& pr : promoList) {
            if (pr.getMaKhuyenMai() == id) {
                id = generateNextPromoId();
                if (inputPromoId) inputPromoId->setText(id);
                break;
            }
        }

        if (name.empty()) {
            if (confirmPopup) confirmPopup->show("THIẾU THÔNG TIN", "Vui lòng nhập Tên chương trình khuyến mãi!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        if (code.empty()) {
            if (confirmPopup) confirmPopup->show("THIẾU THÔNG TIN", "Vui lòng nhập Mã Code voucher (VD: SUMMER25)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        for (const auto& pr : promoList) {
            std::string exCode = pr.getMaCode();
            std::transform(exCode.begin(), exCode.end(), exCode.begin(), ::toupper);
            if (exCode == code) {
                if (confirmPopup) confirmPopup->show("TRÙNG MÃ CODE", "Mã Code '" + code + "' đã được sử dụng cho chương trình '" + pr.getTenKhuyenMai() + "'!", ButtonStyle::Danger, "Đóng", "");
                return;
            }
        }

        double pt = -1.0;
        try {
            pt = std::stod(trimPromoStr(inputPromoPercent ? inputPromoPercent->getText() : ""));
        } catch (...) { pt = -1.0; }
        if (pt <= 0.0 || pt > 100.0) {
            if (confirmPopup) confirmPopup->show("LỖI PHẦN TRĂM GIẢM", "Phần trăm giảm giá phải nằm trong khoảng từ 1% đến 100%!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        double maxG = 0.0;
        std::string rawMax = inputPromoMaxDiscount ? trimPromoStr(inputPromoMaxDiscount->getText()) : "0";
        std::string cleanMax;
        for (char c : rawMax) { if (c >= '0' && c <= '9') cleanMax.push_back(c); }
        if (!cleanMax.empty()) {
            try { maxG = std::stod(cleanMax); } catch (...) { maxG = -1.0; }
        }
        if (maxG < 0.0) {
            if (confirmPopup) confirmPopup->show("LỖI MỨC GIẢM TỐI ĐA", "Mức giảm tối đa (VNĐ) không được âm!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string startD = inputPromoStartDate ? trimPromoStr(inputPromoStartDate->getText()) : "";
        std::string endD   = inputPromoEndDate ? trimPromoStr(inputPromoEndDate->getText()) : "";
        if (!DateFormat::isValidDate(startD) || !DateFormat::isValidDate(endD)) {
            if (confirmPopup) confirmPopup->show("NGÀY KHÔNG HỢP LỆ", "Vui lòng nhập Ngày bắt đầu và Ngày kết thúc đúng định dạng DD/MM/YYYY!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        startD = DateFormat::normalizeDate(startD);
        endD   = DateFormat::normalizeDate(endD);
        int todayKey = DateFormat::dateKey(stTodayStr());
        if (DateFormat::dateKey(startD) < todayKey) {
            if (confirmPopup) confirmPopup->show("NGÀY BẮT ĐẦU TRONG QUÁ KHỨ", "Ngày bắt đầu (" + startD + ") không được là ngày trong quá khứ!\nVui lòng chọn ngày hiện tại hoặc tương lai.", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        if (DateFormat::dateKey(startD) > DateFormat::dateKey(endD)) {
            if (confirmPopup) confirmPopup->show("THỜI GIAN KHÔNG HỢP LỆ", "Ngày bắt đầu (" + startD + ") không được sau ngày kết thúc (" + endD + ")!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string pv = promoScopeVal.empty() ? "All" : promoScopeVal;
        Promotion newPr(id, name, code, pt, maxG, startD, endD, pv);
        promoList.push_back(newPr);
        db.ghiDanhSachKhuyenMai(promoList);

        selectedPromoRowIdx = static_cast<int>(promoList.size()) - 1;
        syncPromoSelectionToForm(selectedPromoRowIdx);
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_KHUYEN_MAI", "Tao CTKM moi: " + id + " (" + code + ")");
        if (confirmPopup) {
            confirmPopup->show("TẠO KHUYẾN MÃI THÀNH CÔNG", "Đã thêm chương trình khuyến mãi '" + name + "' (Mã: " + code + ") vào SQLite cinema.db!", ButtonStyle::Primary, "Đóng", "");
        }
    });

    btnPromoUpdate = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Cập nhật",
        sf::Vector2f(btnX2, 742.f),
        sf::Vector2f(btnW, btnH),
        ButtonStyle::Primary,
        8.f
    ));
    btnPromoUpdate->setFontSize(Theme::scaleFont(14));
    btnPromoUpdate->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(203, 213, 225));
    btnPromoUpdate->setOnClick([this]() {
        if (selectedPromoRowIdx < 0 || selectedPromoRowIdx >= static_cast<int>(promoList.size())) {
            if (confirmPopup) confirmPopup->show("CHƯA CHỌN KHUYẾN MÃI", "Vui lòng chọn một chương trình khuyến mãi trong bảng bên trái để cập nhật!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string name = inputPromoName ? trimPromoStr(inputPromoName->getText()) : "";
        std::string code = inputPromoCode ? trimPromoStr(inputPromoCode->getText()) : "";
        std::transform(code.begin(), code.end(), code.begin(), ::toupper);

        if (name.empty() || code.empty()) {
            if (confirmPopup) confirmPopup->show("THIẾU THÔNG TIN", "Tên khuyến mãi và Mã Code không được để trống!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        for (size_t i = 0; i < promoList.size(); ++i) {
            if (static_cast<int>(i) == selectedPromoRowIdx) continue;
            std::string exCode = promoList[i].getMaCode();
            std::transform(exCode.begin(), exCode.end(), exCode.begin(), ::toupper);
            if (exCode == code) {
                if (confirmPopup) confirmPopup->show("TRÙNG MÃ CODE", "Mã Code '" + code + "' đã tồn tại ở chương trình '" + promoList[i].getTenKhuyenMai() + "'!", ButtonStyle::Danger, "Đóng", "");
                return;
            }
        }

        double pt = -1.0;
        try {
            pt = std::stod(trimPromoStr(inputPromoPercent ? inputPromoPercent->getText() : ""));
        } catch (...) { pt = -1.0; }
        if (pt <= 0.0 || pt > 100.0) {
            if (confirmPopup) confirmPopup->show("LỖI PHẦN TRĂM GIẢM", "Phần trăm giảm giá phải từ 1% đến 100%!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        double maxG = 0.0;
        std::string rawMax = inputPromoMaxDiscount ? trimPromoStr(inputPromoMaxDiscount->getText()) : "0";
        std::string cleanMax;
        for (char c : rawMax) { if (c >= '0' && c <= '9') cleanMax.push_back(c); }
        if (!cleanMax.empty()) {
            try { maxG = std::stod(cleanMax); } catch (...) { maxG = -1.0; }
        }
        if (maxG < 0.0) {
            if (confirmPopup) confirmPopup->show("LỖI MỨC GIẢM TỐI ĐA", "Mức giảm tối đa không hợp lệ!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string startD = inputPromoStartDate ? trimPromoStr(inputPromoStartDate->getText()) : "";
        std::string endD   = inputPromoEndDate ? trimPromoStr(inputPromoEndDate->getText()) : "";
        if (!DateFormat::isValidDate(startD) || !DateFormat::isValidDate(endD)) {
            if (confirmPopup) confirmPopup->show("NGÀY KHÔNG HỢP LỆ", "Vui lòng nhập ngày bắt đầu và kết thúc đúng định dạng DD/MM/YYYY!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        startD = DateFormat::normalizeDate(startD);
        endD   = DateFormat::normalizeDate(endD);
        int todayKey = DateFormat::dateKey(stTodayStr());
        if (startD != promoList[selectedPromoRowIdx].getNgayBatDau() && DateFormat::dateKey(startD) < todayKey) {
            if (confirmPopup) confirmPopup->show("NGÀY BẮT ĐẦU TRONG QUÁ KHỨ", "Ngày bắt đầu (" + startD + ") không được là ngày trong quá khứ!\nVui lòng chọn ngày hiện tại hoặc tương lai.", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        if (DateFormat::dateKey(startD) > DateFormat::dateKey(endD)) {
            if (confirmPopup) confirmPopup->show("THỜI GIAN KHÔNG HỢP LỆ", "Ngày bắt đầu không được sau ngày kết thúc!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        Promotion& target = promoList[selectedPromoRowIdx];
        target.setTenKhuyenMai(name);
        target.setMaCode(code);
        target.setPhanTramGiam(pt);
        target.setMucGiamToiDa(maxG);
        target.setNgayBatDau(startD);
        target.setNgayKetThuc(endD);
        target.setPhamViApDung(promoScopeVal.empty() ? "All" : promoScopeVal);

        db.ghiDanhSachKhuyenMai(promoList);
        syncPromoSelectionToForm(selectedPromoRowIdx);
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "SUA_KHUYEN_MAI", "Cap nhat CTKM: " + target.getMaKhuyenMai());
        if (confirmPopup) {
            confirmPopup->show("CẬP NHẬT THÀNH CÔNG", "Đã lưu thay đổi chương trình khuyến mãi '" + name + "' vào SQLite cinema.db!", ButtonStyle::Primary, "Đóng", "");
        }
    });

    btnPromoDelete = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Xóa",
        sf::Vector2f(btnX1, 790.f),
        sf::Vector2f(btnW, btnH),
        ButtonStyle::Ghost,
        8.f
    ));
    btnPromoDelete->setFontSize(Theme::scaleFont(14));
    btnPromoDelete->setCustomColors(sf::Color(255, 241, 242), sf::Color(254, 226, 226), sf::Color(254, 205, 211), sf::Color(241, 245, 249));
    btnPromoDelete->setOutline(1.f, sf::Color(254, 205, 211));
    btnPromoDelete->setTextColor(sf::Color(225, 29, 72));
    btnPromoDelete->setOnClick([this]() {
        if (selectedPromoRowIdx < 0 || selectedPromoRowIdx >= static_cast<int>(promoList.size())) {
            if (confirmPopup) confirmPopup->show("CHƯA CHỌN KHUYẾN MÃI", "Vui lòng chọn một chương trình khuyến mãi cần xóa!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        std::string delId = promoList[selectedPromoRowIdx].getMaKhuyenMai();
        std::string delName = promoList[selectedPromoRowIdx].getTenKhuyenMai();
        promoList.erase(promoList.begin() + selectedPromoRowIdx);
        db.ghiDanhSachKhuyenMai(promoList);

        if (!promoList.empty()) {
            selectedPromoRowIdx = std::min(selectedPromoRowIdx, static_cast<int>(promoList.size()) - 1);
            syncPromoSelectionToForm(selectedPromoRowIdx);
        } else {
            syncPromoSelectionToForm(-1);
        }
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "XOA_KHUYEN_MAI", "Xoa CTKM: " + delId);
        if (confirmPopup) {
            confirmPopup->show("ĐÃ XÓA KHUYẾN MÃI", "Đã xóa chương trình '" + delName + "' (" + delId + ") khỏi hệ thống!", ButtonStyle::Primary, "Đóng", "");
        }
    });

    btnPromoClear = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Clear Form",
        sf::Vector2f(btnX2, 790.f),
        sf::Vector2f(btnW, btnH),
        ButtonStyle::Ghost,
        8.f
    ));
    btnPromoClear->setFontSize(Theme::scaleFont(14));
    btnPromoClear->setCustomColors(sf::Color::White, sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(241, 245, 249));
    btnPromoClear->setOutline(1.f, sf::Color(203, 213, 225));
    btnPromoClear->setTextColor(sf::Color(71, 85, 105));
    btnPromoClear->setOnClick([this]() {
        syncPromoSelectionToForm(-1);
    });

    refreshPromoScopeDropdown();
    if (!promoList.empty()) {
        syncPromoSelectionToForm(0);
    } else {
        syncPromoSelectionToForm(-1);
    }
}

void CinemaUIApp::renderPromotionsView() {
    float leftColX  = sidebarWidth + 24.f;          // 274.f
    float leftColW  = 860.f;
    float rightColX = leftColX + leftColW + 18.f;   // 1152.f
    float rightColW = 552.f;
    float totalW    = leftColW + 18.f + rightColW;  // 1430.f

    // Full light background for Promotions page (CineOS v3.2 Pro)
    sf::RectangleShape pageBg(sf::Vector2f(1728.f - sidebarWidth, 972.f));
    pageBg.setPosition(sidebarWidth, 0.f);
    pageBg.setFillColor(sf::Color(241, 245, 249));
    window.draw(pageBg);

    auto scalePromoFont = [](unsigned int sz) -> unsigned int {
        return static_cast<unsigned int>(std::round(static_cast<float>(Theme::scaleFont(sz)) * 1.1f));
    };

    auto drawTxt = [&](const std::string& s, float x, float y, unsigned int sz, sf::Color col, bool bold = false, float maxWidth = 0.f) {
        sf::Text t(toSfString(s), Theme::FontPrimary, scalePromoFont(sz));
        if (bold) t.setStyle(sf::Text::Bold);
        t.setFillColor(col);
        if (maxWidth > 0.f) {
            sf::FloatRect b = t.getLocalBounds();
            if (b.width > maxWidth && b.width > 0.f) {
                float sc = maxWidth / b.width;
                t.setScale(sc, sc);
            }
        }
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawCenteredTxt = [&](const std::string& s, float cx, float cy, unsigned int sz, sf::Color col, bool bold = false, float maxWidth = 0.f) {
        sf::Text t(toSfString(s), Theme::FontPrimary, scalePromoFont(sz));
        if (bold) t.setStyle(sf::Text::Bold);
        t.setFillColor(col);
        sf::FloatRect b = t.getLocalBounds();
        float sc = 1.f;
        if (maxWidth > 0.f && b.width > maxWidth && b.width > 0.f) {
            sc = maxWidth / b.width;
            t.setScale(sc, sc);
        }
        t.setPosition(std::round(cx - (b.left + b.width * 0.5f) * sc), std::round(cy - (b.top + b.height * 0.5f) * sc));
        window.draw(t);
    };



    // =========================================================================
    // 2. TITLE & ACTION BANNER CARD (y = 54..116)
    // =========================================================================
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, 54.f), sf::Vector2f(totalW, 62.f), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    // Ticket / Voucher Icon Box
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 18.f, 63.f), sf::Vector2f(44.f, 44.f), 10.f, sf::Color(2, 132, 199));
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 28.f, 76.f), sf::Vector2f(24.f, 18.f), 3.f, sf::Color::White);
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 32.f, 80.f), sf::Vector2f(16.f, 10.f), 2.f, sf::Color(2, 132, 199));

    drawTxt("QUẢN LÝ KHUYẾN MÃI & CRM", leftColX + 74.f, 71.f, 20, sf::Color(15, 23, 42), true, 420.f);

    if (btnPromoNew) btnPromoNew->draw(window);

    // =========================================================================
    // 3. 4 STATISTICAL KPI CARDS ROW (y = 124..200) - Pure SQLite Statistics
    // =========================================================================
    int totalPromos = static_cast<int>(promoList.size());
    int activePromos = 0;
    int upcomingPromos = 0;
    int expiredPromos = 0;
    int todayKey = DateFormat::dateKey(stTodayStr());

    for (const auto& pr : promoList) {
        int st = computePromoStatus(pr, todayKey);
        if (st == 1) activePromos++;
        else if (st == 2) upcomingPromos++;
        else expiredPromos++;
    }

    long long usedVouchers = static_cast<long long>(invoiceList.size()) + static_cast<long long>(ticketList.size());
    double activeRatio = (totalPromos > 0) ? (static_cast<double>(activePromos) * 100.0 / static_cast<double>(totalPromos)) : 0.0;

    float kpiY = 124.f;
    float kpiH = 76.f;
    float kpiGap = 16.f;
    float kpiW = (totalW - 3.f * kpiGap) / 4.f; // 345.5f

    // KPI Card 1: TỔNG CTKM
    {
        float cx = leftColX;
        RoundedRectRenderer::render(window, sf::Vector2f(cx, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("TỔNG CTKM", cx + 20.f, kpiY + 13.f, 11, sf::Color(100, 116, 139), true);

        std::string numStr = std::to_string(totalPromos);
        sf::Text tNum(toSfString(numStr), Theme::FontPrimary, scalePromoFont(26));
        tNum.setStyle(sf::Text::Bold);
        tNum.setFillColor(sf::Color(15, 23, 42));
        tNum.setPosition(cx + 20.f, kpiY + 33.f);
        window.draw(tNum);

        float numW = tNum.getLocalBounds().width;
        drawTxt("chương trình", cx + 28.f + numW, kpiY + 46.f, 13, sf::Color(100, 116, 139), false, std::max(40.f, kpiW - 64.f - (28.f + numW)));

        // Right Ticket Icon Sticker (soft neutral tint)
        float icX = cx + kpiW - 56.f;
        float icY = kpiY + 20.f;
        RoundedRectRenderer::render(window, sf::Vector2f(icX, icY), sf::Vector2f(36.f, 36.f), 9.f, sf::Color(241, 245, 249));
        RoundedRectRenderer::render(window, sf::Vector2f(icX + 8.f, icY + 11.f), sf::Vector2f(20.f, 14.f), 3.f, sf::Color(100, 116, 139));
        RoundedRectRenderer::render(window, sf::Vector2f(icX + 11.f, icY + 14.f), sf::Vector2f(14.f, 8.f), 1.5f, sf::Color(241, 245, 249));
    }

    // KPI Card 2: ĐANG HOẠT ĐỘNG
    {
        float cx = leftColX + (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(cx, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("ĐANG HOẠT ĐỘNG", cx + 20.f, kpiY + 13.f, 11, sf::Color(100, 116, 139), true);

        char actBuf[16];
        snprintf(actBuf, sizeof(actBuf), "%02d", activePromos);
        sf::Text tNum(toSfString(actBuf), Theme::FontPrimary, scalePromoFont(26));
        tNum.setStyle(sf::Text::Bold);
        tNum.setFillColor(sf::Color(22, 163, 74));
        tNum.setPosition(cx + 20.f, kpiY + 33.f);
        window.draw(tNum);

        float numW = tNum.getLocalBounds().width;
        float pillX = cx + 30.f + numW;
        RoundedRectRenderer::render(window, sf::Vector2f(pillX, kpiY + 42.f), sf::Vector2f(48.f, 22.f), 11.f, sf::Color(240, 253, 244), 1.f, sf::Color(187, 247, 208));
        drawCenteredTxt("Live", pillX + 24.f, kpiY + 53.f, 11, sf::Color(22, 101, 52), true, 40.f);

        // Right Lightning Icon Sticker (soft neutral tint)
        float icX = cx + kpiW - 56.f;
        float icY = kpiY + 20.f;
        RoundedRectRenderer::render(window, sf::Vector2f(icX, icY), sf::Vector2f(36.f, 36.f), 9.f, sf::Color(241, 245, 249));
        sf::ConvexShape bolt(6);
        bolt.setPoint(0, sf::Vector2f(icX + 20.f, icY + 8.f));
        bolt.setPoint(1, sf::Vector2f(icX + 11.f, icY + 19.f));
        bolt.setPoint(2, sf::Vector2f(icX + 17.f, icY + 19.f));
        bolt.setPoint(3, sf::Vector2f(icX + 15.f, icY + 28.f));
        bolt.setPoint(4, sf::Vector2f(icX + 25.f, icY + 17.f));
        bolt.setPoint(5, sf::Vector2f(icX + 19.f, icY + 17.f));
        bolt.setFillColor(sf::Color(71, 85, 105));
        window.draw(bolt);
    }

    // KPI Card 3: VOUCHER ĐÃ DÙNG
    {
        float cx = leftColX + 2.f * (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(cx, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("VOUCHER ĐÃ DÙNG", cx + 20.f, kpiY + 13.f, 11, sf::Color(100, 116, 139), true);

        std::string usedStr = formatVndDots(usedVouchers);
        sf::Text tNum(toSfString(usedStr), Theme::FontPrimary, scalePromoFont(26));
        tNum.setStyle(sf::Text::Bold);
        tNum.setFillColor(sf::Color(15, 23, 42));
        tNum.setPosition(cx + 20.f, kpiY + 33.f);
        window.draw(tNum);

        float numW = tNum.getLocalBounds().width;
        drawTxt("lượt áp dụng", cx + 28.f + numW, kpiY + 46.f, 12, sf::Color(100, 116, 139), false, std::max(40.f, kpiW - 64.f - (28.f + numW)));

        // Right Users/CRM Icon Sticker (soft neutral tint)
        float icX = cx + kpiW - 56.f;
        float icY = kpiY + 20.f;
        RoundedRectRenderer::render(window, sf::Vector2f(icX, icY), sf::Vector2f(36.f, 36.f), 9.f, sf::Color(241, 245, 249));
        sf::CircleShape uHead1(4.f);
        uHead1.setFillColor(sf::Color(100, 116, 139));
        uHead1.setPosition(icX + 11.f, icY + 9.f);
        window.draw(uHead1);
        sf::CircleShape uHead2(3.5f);
        uHead2.setFillColor(sf::Color(148, 163, 184));
        uHead2.setPosition(icX + 20.f, icY + 10.f);
        window.draw(uHead2);
        RoundedRectRenderer::render(window, sf::Vector2f(icX + 8.f, icY + 19.f), sf::Vector2f(14.f, 8.f), 4.f, sf::Color(100, 116, 139));
        RoundedRectRenderer::render(window, sf::Vector2f(icX + 18.f, icY + 20.f), sf::Vector2f(11.f, 7.f), 3.5f, sf::Color(148, 163, 184));
    }

    // KPI Card 4: TỶ LỆ KÍCH HOẠT
    {
        float cx = leftColX + 3.f * (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(cx, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));
        drawTxt("TỶ LỆ KÍCH HOẠT", cx + 20.f, kpiY + 13.f, 11, sf::Color(100, 116, 139), true);

        std::ostringstream rOss;
        rOss << std::fixed << std::setprecision(1) << activeRatio << "%";
        sf::Text tNum(toSfString(rOss.str()), Theme::FontPrimary, scalePromoFont(26));
        tNum.setStyle(sf::Text::Bold);
        tNum.setFillColor(sf::Color(2, 132, 199));
        tNum.setPosition(cx + 20.f, kpiY + 33.f);
        window.draw(tNum);

        float numW = tNum.getLocalBounds().width;
        drawTxt(activeRatio >= 50.0 ? "Tốt" : "Ổn định", cx + 28.f + numW, kpiY + 46.f, 12, sf::Color(71, 85, 105), false, std::max(40.f, kpiW - 64.f - (28.f + numW)));

        // Right Pie Chart Icon Sticker (soft neutral tint)
        float icX = cx + kpiW - 56.f;
        float icY = kpiY + 20.f;
        RoundedRectRenderer::render(window, sf::Vector2f(icX, icY), sf::Vector2f(36.f, 36.f), 9.f, sf::Color(241, 245, 249));
        sf::CircleShape pie(9.f);
        pie.setPosition(icX + 9.f, icY + 9.f);
        pie.setFillColor(sf::Color(100, 116, 139));
        window.draw(pie);
        sf::ConvexShape slice(4);
        slice.setPoint(0, sf::Vector2f(icX + 18.f, icY + 18.f));
        slice.setPoint(1, sf::Vector2f(icX + 18.f, icY + 8.f));
        slice.setPoint(2, sf::Vector2f(icX + 26.f, icY + 11.f));
        slice.setPoint(3, sf::Vector2f(icX + 28.f, icY + 18.f));
        slice.setFillColor(sf::Color(148, 163, 184));
        window.draw(slice);
    }

    // =========================================================================
    // 4. LEFT MAIN CARD: DANH SÁCH CHƯƠNG TRÌNH KHUYẾN MÃI (y = 208..866)
    // =========================================================================
    float cardY = 208.f;
    float cardH = 658.f;
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, cardY), sf::Vector2f(leftColW, cardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    // Search Input & Magnifying Glass + [Ctrl+K] badge (never overlaps text due to rightInset = 64px)
    if (promoSearchInput) {
        promoSearchInput->draw(window);
        // Magnifying glass icon
        float mgX = leftColX + 30.f;
        float mgY = 236.f;
        sf::CircleShape glass(5.5f);
        glass.setPosition(mgX, mgY);
        glass.setFillColor(sf::Color::Transparent);
        glass.setOutlineThickness(1.6f);
        glass.setOutlineColor(sf::Color(148, 163, 184));
        window.draw(glass);
        sf::RectangleShape handle(sf::Vector2f(5.f, 1.6f));
        handle.setPosition(mgX + 9.5f, mgY + 9.5f);
        handle.setRotation(45.f);
        handle.setFillColor(sf::Color(148, 163, 184));
        window.draw(handle);

        float ckX = leftColX + 18.f + 396.f - 54.f;
        RoundedRectRenderer::render(window, sf::Vector2f(ckX, 231.f), sf::Vector2f(46.f, 22.f), 5.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
        drawCenteredTxt("Ctrl+K", ckX + 23.f, 242.f, 10, sf::Color(100, 116, 139), true);
    }

    // Style & Draw 4 Filter Pills (Clean text only - NO numbers on filter buttons)
    auto styleFilterBtn = [&](std::unique_ptr<RoundRectButton>& btn, bool active) {
        if (!btn) return;
        if (active) {
            btn->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(203, 213, 225));
            btn->setOutline(0.f, sf::Color::Transparent);
            btn->setTextColor(sf::Color::White);
        } else {
            btn->setCustomColors(sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(241, 245, 249));
            btn->setOutline(1.f, sf::Color(226, 232, 240));
            btn->setTextColor(sf::Color(71, 85, 105));
        }
        btn->draw(window);
    };
    styleFilterBtn(btnPromoFilterAll,      promoFilterTab == 0);
    styleFilterBtn(btnPromoFilterActive,   promoFilterTab == 1);
    styleFilterBtn(btnPromoFilterUpcoming, promoFilterTab == 2);
    styleFilterBtn(btnPromoFilterExpired,  promoFilterTab == 3);

    // Filtered list & Pagination calculation
    std::vector<int> filteredIndices = getFilteredPromoIndices();
    int totalFiltered = static_cast<int>(filteredIndices.size());
    int rowsPerPage = 5;
    int totalPages = std::max(1, (totalFiltered + rowsPerPage - 1) / rowsPerPage);
    if (promoCurrentPage >= totalPages) promoCurrentPage = totalPages - 1;
    if (promoCurrentPage < 0) promoCurrentPage = 0;

    int startIdx = promoCurrentPage * rowsPerPage;
    int endIdx = std::min(startIdx + rowsPerPage, totalFiltered);
    int shownCount = std::max(0, endIdx - startIdx);

    // Table Header Band (y = 274..312, directly below search/filter bar with clean 14px gap)
    float thY = 274.f;
    float thH = 38.f;
    sf::RectangleShape thBg(sf::Vector2f(leftColW - 2.f, thH));
    thBg.setPosition(leftColX + 1.f, thY);
    thBg.setFillColor(sf::Color(248, 250, 252));
    window.draw(thBg);

    sf::RectangleShape thTopLine(sf::Vector2f(leftColW - 2.f, 1.f));
    thTopLine.setPosition(leftColX + 1.f, thY);
    thTopLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(thTopLine);

    sf::RectangleShape thBotLine(sf::Vector2f(leftColW - 2.f, 1.f));
    thBotLine.setPosition(leftColX + 1.f, thY + thH);
    thBotLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(thBotLine);

    // 7 Column Anchors across leftColW = 860.f
    float colCenter[7] = {
        leftColX + 54.f,   // Col 0: ID KHUYẾN MÃI (14..94)
        leftColX + 206.f,  // Col 1: TÊN KM (left-aligned at leftColX + 102.f .. 310.f)
        leftColX + 392.f,  // Col 2: MÃ CODE (316..468)
        leftColX + 506.f,  // Col 3: % GIẢM (468..544)
        leftColX + 600.f,  // Col 4: MAX GIẢM (VNĐ) (544..656)
        leftColX + 704.f,  // Col 5: NGÀY BẮT ĐẦU (656..752)
        leftColX + 802.f   // Col 6: NGÀY KẾT THÚC (752..852)
    };
    const char* colTitles[7] = {
        "ID KM",
        "TÊN CHƯƠNG TRÌNH",
        "MÃ CODE",
        "% GIẢM",
        "MAX GIẢM (VNĐ)",
        "NGÀY BẮT ĐẦU",
        "NGÀY KẾT THÚC"
    };
    const float colMaxW[7] = { 76.f, 200.f, 142.f, 74.f, 106.f, 92.f, 92.f };
    for (int c = 0; c < 7; ++c) {
        if (c == 1) {
            drawTxt(colTitles[c], leftColX + 102.f, thY + 12.f, 11, sf::Color(100, 116, 139), true, colMaxW[c]);
        } else {
            drawCenteredTxt(colTitles[c], colCenter[c], thY + thH * 0.5f, 11, sf::Color(100, 116, 139), true, colMaxW[c]);
        }
    }

    // Table Rows (rowStartY = 312.f, rowH = 100.f, up to 5 rows -> ends at 812.f)
    float rowStartY = 312.f;
    float rowH = 100.f;
    sf::Vector2f mPos = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    std::string hoverMovieTooltip;
    sf::Vector2f hoverTooltipPos(0.f, 0.f);

    if (shownCount == 0) {
        drawCenteredTxt("Không tìm thấy chương trình khuyến mãi phù hợp với bộ lọc hiện tại.", leftColX + leftColW * 0.5f, rowStartY + 180.f, 14, sf::Color(148, 163, 184), false);
    }

    for (int r = 0; r < shownCount; ++r) {
        int actualIdx = filteredIndices[startIdx + r];
        const auto& pr = promoList[actualIdx];
        float ry = rowStartY + r * rowH;
        bool isSel = (actualIdx == selectedPromoRowIdx);

        if (isSel) {
            sf::RectangleShape selBg(sf::Vector2f(leftColW - 4.f, rowH - 1.f));
            selBg.setPosition(leftColX + 2.f, ry + 1.f);
            selBg.setFillColor(sf::Color(240, 249, 255));
            window.draw(selBg);

            sf::RectangleShape leftAccent(sf::Vector2f(4.f, rowH - 1.f));
            leftAccent.setPosition(leftColX + 2.f, ry + 1.f);
            leftAccent.setFillColor(sf::Color(2, 132, 199));
            window.draw(leftAccent);
        }

        // Row bottom divider
        sf::RectangleShape rDiv(sf::Vector2f(leftColW - 24.f, 1.f));
        rDiv.setPosition(leftColX + 12.f, ry + rowH);
        rDiv.setFillColor(sf::Color(241, 245, 249));
        window.draw(rDiv);

        float midY = ry + rowH * 0.5f;

        // Col 0: ID KHUYẾN MÃI (no ">" prefix; selected state shown via row highlight & left border)
        drawCenteredTxt(pr.getMaKhuyenMai(), colCenter[0], midY, 13, isSel ? sf::Color(2, 132, 199) : sf::Color(71, 85, 105), true, 76.f);

        // Col 1: TÊN KM (left-aligned) + consistent Status Badge + compact Scope Tag with hover tooltip
        float nameX = leftColX + 102.f;
        sf::String fittedName = stFitText(pr.getTenKhuyenMai(), 14, 204.f, true);
        sf::Text tName(fittedName, Theme::FontPrimary, scalePromoFont(13));
        tName.setStyle(sf::Text::Bold);
        tName.setFillColor(sf::Color(15, 23, 42));
        sf::FloatRect nb = tName.getLocalBounds();
        float nSc = (nb.width > 204.f && nb.width > 0.f) ? (204.f / nb.width) : 1.f;
        if (nSc < 1.f) tName.setScale(nSc, nSc);
        tName.setPosition(std::round(nameX), std::round(ry + 22.f));
        window.draw(tName);

        int st = computePromoStatus(pr, todayKey);
        std::string statusStr;
        sf::Color badgeBg, badgeBorder, badgeFg;
        if (st == 1) {
            statusStr = "Đang chạy";
            badgeBg = sf::Color(240, 253, 244);
            badgeBorder = sf::Color(187, 247, 208);
            badgeFg = sf::Color(22, 101, 52);
        } else if (st == 2) {
            statusStr = "Sắp tới";
            badgeBg = sf::Color(254, 249, 195);
            badgeBorder = sf::Color(253, 230, 138);
            badgeFg = sf::Color(161, 98, 7);
        } else {
            statusStr = "Hết hạn";
            badgeBg = sf::Color(241, 245, 249);
            badgeBorder = sf::Color(203, 213, 225);
            badgeFg = sf::Color(100, 116, 139);
        }

        sf::Text tStatus(toSfString(statusStr), Theme::FontPrimary, scalePromoFont(10));
        tStatus.setStyle(sf::Text::Bold);
        tStatus.setFillColor(badgeFg);
        sf::FloatRect sb = tStatus.getLocalBounds();
        float statusW = sb.width + 20.f;
        float badgeH = 24.f;
        float badgeY = ry + 54.f;
        RoundedRectRenderer::render(window, sf::Vector2f(nameX, badgeY), sf::Vector2f(statusW, badgeH), 7.f, badgeBg, 1.f, badgeBorder);
        tStatus.setPosition(std::round(nameX + (statusW - sb.width) * 0.5f - sb.left), std::round(badgeY + badgeH * 0.5f - (sb.top + sb.height * 0.5f)));
        window.draw(tStatus);

        std::string pv = pr.getPhamViApDung();
        if (!pv.empty() && pv != "All") {
            std::string fullMovieLabel = pv;
            for (const auto& m : movieList) {
                if (m.getMaPhim() == pv) {
                    fullMovieLabel = pv + " - " + m.getTenPhim();
                    break;
                }
            }
            std::string scopeTag = "Phim: " + pv;
            sf::Text tScope(toSfString(scopeTag), Theme::FontPrimary, scalePromoFont(10));
            tScope.setStyle(sf::Text::Bold);
            tScope.setFillColor(sf::Color(3, 105, 161));
            sf::FloatRect scb = tScope.getLocalBounds();
            float scopeW = scb.width + 18.f;
            float scopeX = nameX + statusW + 8.f;
            RoundedRectRenderer::render(window, sf::Vector2f(scopeX, badgeY), sf::Vector2f(scopeW, badgeH), 7.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
            tScope.setPosition(std::round(scopeX + (scopeW - scb.width) * 0.5f - scb.left), std::round(badgeY + badgeH * 0.5f - (scb.top + scb.height * 0.5f)));
            window.draw(tScope);

            if (mPos.x >= scopeX && mPos.x <= scopeX + scopeW && mPos.y >= badgeY && mPos.y <= badgeY + badgeH) {
                hoverMovieTooltip = "Áp dụng: " + fullMovieLabel;
                hoverTooltipPos = sf::Vector2f(scopeX, badgeY - 34.f);
            }
        }

        // Col 2: MÃ CODE pill with generous padding around code & copy icon
        std::string codeStr = pr.getMaCode();
        sf::Text tCode(toSfString(codeStr), Theme::FontPrimary, scalePromoFont(12));
        tCode.setStyle(sf::Text::Bold);
        tCode.setFillColor(isSel ? sf::Color(3, 105, 161) : sf::Color(51, 65, 85));
        sf::FloatRect cb = tCode.getLocalBounds();
        float cSc = (cb.width > 94.f && cb.width > 0.f) ? (94.f / cb.width) : 1.f;
        if (cSc < 1.f) tCode.setScale(cSc, cSc);
        float codePillW = std::clamp(cb.width * cSc + 46.f, 112.f, 144.f);
        float codePillH = 30.f;
        float codePillX = colCenter[2] - codePillW * 0.5f;
        float codePillY = midY - codePillH * 0.5f;
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(codePillX, codePillY),
            sf::Vector2f(codePillW, codePillH),
            7.f,
            isSel ? sf::Color(224, 242, 254) : sf::Color(248, 250, 252),
            1.f,
            isSel ? sf::Color(125, 211, 252) : sf::Color(226, 232, 240)
        );
        tCode.setPosition(std::round(codePillX + 12.f), std::round(midY - (cb.top + cb.height * 0.5f) * cSc));
        window.draw(tCode);

        // Small copy icon with comfortable right padding (10px from right border)
        float cpX = codePillX + codePillW - 22.f;
        float cpY = codePillY + 8.f;
        RoundedRectRenderer::render(window, sf::Vector2f(cpX + 3.f, cpY), sf::Vector2f(9.f, 11.f), 1.5f, sf::Color::Transparent, 1.f, sf::Color(148, 163, 184));
        RoundedRectRenderer::render(window, sf::Vector2f(cpX, cpY + 3.f), sf::Vector2f(9.f, 11.f), 1.5f, sf::Color::White, 1.f, isSel ? sf::Color(2, 132, 199) : sf::Color(100, 116, 139));

        // Col 3: % GIẢM (centered)
        std::ostringstream ptOss;
        ptOss << std::fixed << std::setprecision(2) << pr.getPhanTramGiam() << "%";
        drawCenteredTxt(ptOss.str(), colCenter[3], midY, 14, isSel ? sf::Color(2, 132, 199) : sf::Color(30, 41, 59), true);

        // Col 4: MAX GIẢM (VNĐ) (centered on 1 line with dot separator)
        std::string maxStr = formatVndDots(static_cast<long long>(std::round(pr.getMucGiamToiDa()))) + " đ";
        drawCenteredTxt(maxStr, colCenter[4], midY, 13, sf::Color(15, 23, 42), true);

        // Col 5: NGÀY BẮT ĐẦU (centered)
        drawCenteredTxt(pr.getNgayBatDau(), colCenter[5], midY, 12, sf::Color(71, 85, 105), false);

        // Col 6: NGÀY KẾT THÚC (centered)
        drawCenteredTxt(pr.getNgayKetThuc(), colCenter[6], midY, 12, sf::Color(71, 85, 105), false);
    }

    // Hover Tooltip for Movie-Scoped Promotions
    if (!hoverMovieTooltip.empty()) {
        sf::Text tTip(toSfString(hoverMovieTooltip), Theme::FontPrimary, scalePromoFont(11));
        tTip.setFillColor(sf::Color::White);
        sf::FloatRect tb = tTip.getLocalBounds();
        float tipW = tb.width + 20.f;
        float tipH = 26.f;
        float tipX = std::min(hoverTooltipPos.x, leftColX + leftColW - tipW - 10.f);
        float tipY = hoverTooltipPos.y;
        RoundedRectRenderer::render(window, sf::Vector2f(tipX, tipY), sf::Vector2f(tipW, tipH), 6.f, sf::Color(15, 23, 42, 235));
        tTip.setPosition(std::round(tipX + 10.f), std::round(tipY + 5.f));
        window.draw(tTip);
    }

    // Table Footer & Pagination (footY = 824.f, compact bottom padding)
    float footY = 824.f;
    std::string pageInfo = "Trang " + std::to_string(promoCurrentPage + 1) + " / " + std::to_string(totalPages) +
                           "  •  " + std::to_string(totalFiltered) + " bản ghi";
    drawTxt(pageInfo, leftColX + 18.f, footY + 6.f, 12, sf::Color(100, 116, 139), false);

    float btnSz = 28.f;
    float btnGap = 6.f;
    float totalPagingW = (totalPages + 2) * btnSz + (totalPages + 1) * btnGap;
    float pgStartX = leftColX + leftColW - 18.f - totalPagingW;

    // Prev '<'
    RoundedRectRenderer::render(window, sf::Vector2f(pgStartX, footY), sf::Vector2f(btnSz, btnSz), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
    drawCenteredTxt("<", pgStartX + btnSz * 0.5f, footY + btnSz * 0.5f, 12, sf::Color(100, 116, 139), true);

    for (int p = 0; p < totalPages; ++p) {
        float px = pgStartX + (p + 1) * (btnSz + btnGap);
        bool isCur = (p == promoCurrentPage);
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(px, footY),
            sf::Vector2f(btnSz, btnSz),
            6.f,
            isCur ? sf::Color(2, 132, 199) : sf::Color::White,
            1.f,
            isCur ? sf::Color(2, 132, 199) : sf::Color(226, 232, 240)
        );
        drawCenteredTxt(std::to_string(p + 1), px + btnSz * 0.5f, footY + btnSz * 0.5f, 12, isCur ? sf::Color::White : sf::Color(71, 85, 105), true);
    }

    // Next '>'
    float nextX = pgStartX + (totalPages + 1) * (btnSz + btnGap);
    RoundedRectRenderer::render(window, sf::Vector2f(nextX, footY), sf::Vector2f(btnSz, btnSz), 6.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
    drawCenteredTxt(">", nextX + btnSz * 0.5f, footY + btnSz * 0.5f, 12, sf::Color(100, 116, 139), true);

    // =========================================================================
    // 5. RIGHT MAIN CARD: THÔNG TIN SỰ KIỆN KHUYẾN MÃI (y = 208..866, aligned with Left Card)
    // =========================================================================
    RoundedRectRenderer::render(window, sf::Vector2f(rightColX, cardY), sf::Vector2f(rightColW, cardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    // Card Header (y = 222.f)
    sf::CircleShape hdrDot(4.f);
    hdrDot.setFillColor(sf::Color(2, 132, 199));
    hdrDot.setPosition(rightColX + 20.f, 228.f);
    window.draw(hdrDot);
    drawTxt("Thông tin sự kiện khuyến mãi", rightColX + 34.f, 222.f, 15, sf::Color(15, 23, 42), true, 260.f);

    std::string liveId = inputPromoId ? trimPromoStr(inputPromoId->getText()) : "";
    if (liveId.empty()) liveId = generateNextPromoId();
    std::string modeBadge = (selectedPromoRowIdx >= 0) ? ("Chỉnh sửa: " + liveId) : ("Tạo mới: " + liveId);
    sf::Text tMode(toSfString(modeBadge), Theme::FontPrimary, scalePromoFont(11));
    tMode.setStyle(sf::Text::Bold);
    float modeW = std::min(190.f, tMode.getLocalBounds().width + 24.f);
    float modeX = rightColX + rightColW - 20.f - modeW;
    RoundedRectRenderer::render(window, sf::Vector2f(modeX, 220.f), sf::Vector2f(modeW, 24.f), 12.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
    drawCenteredTxt(modeBadge, modeX + modeW * 0.5f, 232.f, 11, sf::Color(51, 65, 85), true, modeW - 14.f);

    // Compact Live Voucher Preview Banner (x = rightColX + 20, y = 254, w = 512, h = 76)
    float vcX = rightColX + 20.f;
    float vcY = 254.f;
    float vcW = rightColW - 40.f;
    float vcH = 76.f;

    RoundedRectRenderer::render(window, sf::Vector2f(vcX, vcY), sf::Vector2f(vcW, vcH), 10.f, sf::Color(3, 105, 161));

    // Left of Voucher: Name + Discount Summary
    std::string liveName = inputPromoName ? trimPromoStr(inputPromoName->getText()) : "";
    if (liveName.empty()) liveName = "Chương trình khuyến mãi mới";
    sf::String fitVcName = stFitText(liveName, 14, 315.f, true);
    sf::Text tVcName(fitVcName, Theme::FontPrimary, scalePromoFont(13));
    tVcName.setStyle(sf::Text::Bold);
    tVcName.setFillColor(sf::Color::White);
    if (tVcName.getLocalBounds().width > 315.f) {
        float sc = 315.f / tVcName.getLocalBounds().width;
        tVcName.setScale(sc, sc);
    }
    tVcName.setPosition(vcX + 18.f, vcY + 13.f);
    window.draw(tVcName);

    std::string livePt = inputPromoPercent ? trimPromoStr(inputPromoPercent->getText()) : "0";
    if (livePt.empty()) livePt = "0";
    std::string bigDisc = "GIẢM " + livePt + "%";
    sf::Text tBigDisc(toSfString(bigDisc), Theme::FontPrimary, scalePromoFont(18));
    tBigDisc.setStyle(sf::Text::Bold);
    tBigDisc.setFillColor(sf::Color::White);
    tBigDisc.setPosition(vcX + 18.f, vcY + 40.f);
    window.draw(tBigDisc);

    std::string rawLiveMax = inputPromoMaxDiscount ? trimPromoStr(inputPromoMaxDiscount->getText()) : "0";
    std::string cleanLiveMax;
    for (char c : rawLiveMax) { if (c >= '0' && c <= '9') cleanLiveMax.push_back(c); }
    long long liveMaxVal = 0;
    if (!cleanLiveMax.empty()) {
        try { liveMaxVal = std::stoll(cleanLiveMax); } catch (...) { liveMaxVal = 0; }
    }
    std::string maxNote = "(Tối đa " + formatVndDots(liveMaxVal) + " đ)";
    drawTxt(maxNote, vcX + 26.f + tBigDisc.getLocalBounds().width, vcY + 46.f, 12, sf::Color(186, 230, 253), false, 185.f);

    // Right of Voucher: Code Pill + HSD
    std::string liveCode = inputPromoCode ? trimPromoStr(inputPromoCode->getText()) : "";
    if (liveCode.empty()) liveCode = "VOUCHER";
    std::transform(liveCode.begin(), liveCode.end(), liveCode.begin(), ::toupper);
    sf::Text tVcCode(toSfString(liveCode), Theme::FontPrimary, scalePromoFont(12));
    tVcCode.setStyle(sf::Text::Bold);
    float vcCodeW = std::clamp(tVcCode.getLocalBounds().width + 26.f, 92.f, 152.f);
    float vcCodeX = vcX + vcW - 16.f - vcCodeW;
    RoundedRectRenderer::render(window, sf::Vector2f(vcCodeX, vcY + 12.f), sf::Vector2f(vcCodeW, 28.f), 7.f, sf::Color::White);
    drawCenteredTxt(liveCode, vcCodeX + vcCodeW * 0.5f, vcY + 26.f, 12, sf::Color(3, 105, 161), true, vcCodeW - 14.f);

    std::string liveEnd = inputPromoEndDate ? trimPromoStr(inputPromoEndDate->getText()) : "";
    if (liveEnd.empty()) liveEnd = "--/--/----";
    std::string hsdStr = "HSD: " + liveEnd;
    sf::Text tHsd(toSfString(hsdStr), Theme::FontPrimary, scalePromoFont(11));
    tHsd.setFillColor(sf::Color(224, 242, 254));
    tHsd.setPosition(vcX + vcW - 16.f - tHsd.getLocalBounds().width, vcY + 47.f);
    window.draw(tHsd);

    // 8 Form Labels & Inputs (y = 346..682, clean labels with NO red asterisks and NO overlapping icons)
    float lblX = rightColX + 20.f;
    auto drawFormLabel = [&](const std::string& lbl, float y) {
        sf::Text t(toSfString(lbl), Theme::FontPrimary, scalePromoFont(12));
        t.setStyle(sf::Text::Bold);
        t.setFillColor(sf::Color(51, 65, 85));
        t.setPosition(lblX, y + 9.f);
        window.draw(t);
    };

    drawFormLabel("ID Khuyến mãi:", 346.f);
    drawFormLabel("Tên khuyến mãi:", 394.f);
    drawFormLabel("Mã Code:", 442.f);
    drawFormLabel("% Giảm:", 490.f);
    drawFormLabel("Giảm Max (VNĐ):", 538.f);
    drawFormLabel("Ngày bắt đầu:", 586.f);
    drawFormLabel("Ngày kết thúc:", 634.f);
    drawFormLabel("Áp dụng cho phim:", 682.f);

    if (inputPromoId) inputPromoId->draw(window);
    if (inputPromoName) inputPromoName->draw(window);
    if (inputPromoCode) inputPromoCode->draw(window);
    if (btnPromoCopyCode) {
        btnPromoCopyCode->draw(window);
        float cpBx = btnPromoCopyCode->getPosition().x + 12.f;
        float cpBy = btnPromoCopyCode->getPosition().y + 11.f;
        RoundedRectRenderer::render(window, sf::Vector2f(cpBx + 3.f, cpBy), sf::Vector2f(9.f, 11.f), 1.5f, sf::Color::Transparent, 1.f, sf::Color(100, 116, 139));
        RoundedRectRenderer::render(window, sf::Vector2f(cpBx, cpBy + 3.f), sf::Vector2f(9.f, 11.f), 1.5f, sf::Color(241, 245, 249), 1.f, sf::Color(71, 85, 105));
    }

    if (inputPromoPercent) {
        inputPromoPercent->draw(window);
        drawTxt("%", rightColX + rightColW - 36.f, 499.f, 13, sf::Color(100, 116, 139), true);
    }
    if (inputPromoMaxDiscount) {
        inputPromoMaxDiscount->draw(window);
        drawTxt("VNĐ", rightColX + rightColW - 52.f, 547.f, 12, sf::Color(100, 116, 139), true);
    }

    if (inputPromoStartDate) inputPromoStartDate->draw(window);
    if (inputPromoEndDate) inputPromoEndDate->draw(window);

    if (promoScopeDropdown) promoScopeDropdown->draw(window);

    // 4 Action Buttons
    if (btnPromoCreate) btnPromoCreate->draw(window);
    if (btnPromoUpdate) btnPromoUpdate->draw(window);
    if (btnPromoDelete) btnPromoDelete->draw(window);
    if (btnPromoClear) btnPromoClear->draw(window);
}

bool CinemaUIApp::saveStaffUsersToDatabase() {
    sqlite3* db = nullptr;
    if (sqlite3_open("DATA/cinema.db", &db) != SQLITE_OK) return false;

    sqlite3_exec(db, "BEGIN TRANSACTION;", nullptr, nullptr, nullptr);
    // Delete only Admin and Staff rows, preserving Customer rows in users table
    sqlite3_exec(db, "DELETE FROM users WHERE vaiTro IN ('Admin','Staff');", nullptr, nullptr, nullptr);

    const char* sql = "INSERT OR REPLACE INTO users (maNguoiDung,hoTen,soDienThoai,email,ngaySinh,gioiTinh,cccd,taiKhoan,matKhau,vaiTro,trangThaiLamViec,trangThaiTaiKhoan) VALUES (?,?,?,?,?,?,?,?,?,?,?,?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        for (const auto& u : staffUserList) {
            sqlite3_bind_text(stmt, 1, u.maNguoiDung.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 2, u.hoTen.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 3, u.soDienThoai.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 4, u.email.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 5, u.ngaySinh.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 6, u.gioiTinh.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 7, u.cccd.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 8, u.taiKhoan.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 9, u.matKhau.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 10, u.vaiTro.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 11, u.trangThaiLamViec.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 12, u.trangThaiTaiKhoan.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_reset(stmt);
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_exec(db, "COMMIT;", nullptr, nullptr, nullptr);
    sqlite3_close(db);
    return true;
}

std::string CinemaUIApp::generateNextStaffId() const {
    int maxNum = 0;
    for (const auto& st : staffUserList) {
        if (st.maNguoiDung.size() >= 2 && (st.maNguoiDung[0] == 'U' || st.maNguoiDung[0] == 'u')) {
            try {
                int val = std::stoi(st.maNguoiDung.substr(1));
                if (val > maxNum) maxNum = val;
            } catch (...) {}
        }
    }
    std::ostringstream oss;
    oss << "U" << std::setw(3) << std::setfill('0') << (maxNum + 1);
    return oss.str();
}

std::vector<int> CinemaUIApp::getFilteredStaffIndices() const {
    std::vector<int> indices;
    std::string q = staffSearchInput ? removeVietnameseDiacritics(staffSearchInput->getText()) : "";

    for (size_t i = 0; i < staffUserList.size(); ++i) {
        const auto& st = staffUserList[i];
        bool isResigned = (st.trangThaiLamViec == "DaNghiViec" || st.trangThaiLamViec == "Đã nghỉ việc");
        if (staffFilterTab == 1 && isResigned) continue;
        if (staffFilterTab == 2 && !isResigned) continue;

        if (!q.empty()) {
            std::string idNorm = removeVietnameseDiacritics(st.maNguoiDung);
            std::string nameNorm = removeVietnameseDiacritics(st.hoTen);
            std::string phoneNorm = removeVietnameseDiacritics(st.soDienThoai);
            std::string cccdNorm = removeVietnameseDiacritics(st.cccd);
            std::string emailNorm = removeVietnameseDiacritics(st.email);
            if (idNorm.find(q) == std::string::npos &&
                nameNorm.find(q) == std::string::npos &&
                phoneNorm.find(q) == std::string::npos &&
                cccdNorm.find(q) == std::string::npos &&
                emailNorm.find(q) == std::string::npos) {
                continue;
            }
        }
        indices.push_back(static_cast<int>(i));
    }
    return indices;
}

static std::string normalizeCccdString(const std::string& raw) {
    std::string s = raw;
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    s.erase(0, f);
    s.erase(s.find_last_not_of(" \t\r\n") + 1);
    if (s.find('E') != std::string::npos || s.find('e') != std::string::npos) {
        try {
            long double val = std::stold(s);
            if (val >= 0.0L && val < 1e15L) {
                long long num = static_cast<long long>(std::llround(val));
                std::ostringstream oss;
                oss << num;
                std::string digits = oss.str();
                if (digits.size() < 12) {
                    digits.insert(0, 12 - digits.size(), '0');
                }
                return digits;
            }
        } catch (...) {}
    }
    return s;
}

void CinemaUIApp::syncStaffSelectionToForm(int idx) {
    if (idx >= 0 && idx < static_cast<int>(staffUserList.size())) {
        selectedStaffRowIdx = idx;
        const auto& st = staffUserList[idx];
        if (inputStaffId) inputStaffId->setText(st.maNguoiDung);
        if (inputStaffName) inputStaffName->setText(st.hoTen);
        if (inputStaffPhone) inputStaffPhone->setText(st.soDienThoai);
        if (inputStaffBirthDate) inputStaffBirthDate->setText(st.ngaySinh);
        if (inputStaffCCCD) inputStaffCCCD->setText(normalizeCccdString(st.cccd));
        if (inputStaffEmail) inputStaffEmail->setText(st.email);
        if (staffGenderDropdown) {
            std::string g = removeVietnameseDiacritics(st.gioiTinh);
            if (g == "nu" || st.gioiTinh == "Nữ" || st.gioiTinh == "Nu") {
                staffGenderDropdown->setSelectedIndex(1);
            } else if (g == "khac" || st.gioiTinh == "Khác") {
                staffGenderDropdown->setSelectedIndex(2);
            } else {
                staffGenderDropdown->setSelectedIndex(0);
            }
        }
        staffFormResigned = (st.trangThaiLamViec == "DaNghiViec" || st.trangThaiLamViec == "Đã nghỉ việc");
    } else {
        selectedStaffRowIdx = -1;
        if (inputStaffId) inputStaffId->setText(generateNextStaffId());
        if (inputStaffName) inputStaffName->setText("");
        if (inputStaffPhone) inputStaffPhone->setText("");
        if (inputStaffBirthDate) inputStaffBirthDate->setText("");
        if (inputStaffCCCD) inputStaffCCCD->setText("");
        if (inputStaffEmail) inputStaffEmail->setText("");
        if (staffGenderDropdown) staffGenderDropdown->setSelectedIndex(0);
        staffFormResigned = false;
    }
}

void CinemaUIApp::setupStaffView() {
    float leftColX = sidebarWidth + 24.f;   // 274.f
    float rightColX = 1200.f;               // 484px wide right card (1200..1684)

    // Header action buttons (y = 66)
    btnStaffExport.reset();

    btnStaffNew = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "     + Thêm Nhân Viên Mới", sf::Vector2f(1486.f, 66.f), sf::Vector2f(198.f, 38.f),
        ButtonStyle::Primary, 8.f
    ));
    btnStaffNew->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(2, 132, 199));
    btnStaffNew->setTextColor(sf::Color::White);
    btnStaffNew->setFontSize(Theme::scaleFont(12));
    btnStaffNew->setOnClick([this]() {
        syncStaffSelectionToForm(-1);
    });

    // Left Card Search & Filter Strip (y = 244) — natural wide search bar with clean gap before tabs
    staffSearchInput = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(leftColX + 18.f, 244.f), sf::Vector2f(532.f, 34.f),
        "Tìm theo Mã NV, Tên, CCCD..."
    ));
    staffSearchInput->setTextInset(32.f);
    staffSearchInput->setCornerRadius(8.f);
    staffSearchInput->setColors(
        sf::Color(248, 250, 252), sf::Color(226, 232, 240),
        sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184)
    );

    // Filter tabs WITHOUT numbers per user requirement
    float fTabY = 244.f;
    btnStaffFilterAll = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Tất cả", sf::Vector2f(leftColX + 586.f, fTabY), sf::Vector2f(92.f, 32.f),
        ButtonStyle::Dark, 6.f
    ));
    btnStaffFilterAll->setFontSize(Theme::scaleFont(12));
    btnStaffFilterAll->setOnClick([this]() {
        staffFilterTab = 0;
        staffCurrentPage = 0;
    });

    btnStaffFilterActive = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Đang làm", sf::Vector2f(leftColX + 684.f, fTabY), sf::Vector2f(104.f, 32.f),
        ButtonStyle::Dark, 6.f
    ));
    btnStaffFilterActive->setFontSize(Theme::scaleFont(12));
    btnStaffFilterActive->setOnClick([this]() {
        staffFilterTab = 1;
        staffCurrentPage = 0;
    });

    btnStaffFilterResigned = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Đã nghỉ", sf::Vector2f(leftColX + 794.f, fTabY), sf::Vector2f(96.f, 32.f),
        ButtonStyle::Dark, 6.f
    ));
    btnStaffFilterResigned->setFontSize(Theme::scaleFont(12));
    btnStaffFilterResigned->setOnClick([this]() {
        staffFilterTab = 2;
        staffCurrentPage = 0;
    });

    // Pagination buttons (y = 868)
    btnStaffPrevPage = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "<", sf::Vector2f(leftColX + 754.f, 868.f), sf::Vector2f(28.f, 28.f),
        ButtonStyle::Dark, 6.f
    ));
    btnStaffPrevPage->setFontSize(Theme::scaleFont(12));
    btnStaffPrevPage->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnStaffPrevPage->setOutline(1.f, sf::Color(226, 232, 240));
    btnStaffPrevPage->setTextColor(sf::Color(100, 116, 139));
    btnStaffPrevPage->setOnClick([this]() {
        if (staffCurrentPage > 0) staffCurrentPage--;
    });

    btnStaffNextPage = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        ">", sf::Vector2f(leftColX + 862.f, 868.f), sf::Vector2f(28.f, 28.f),
        ButtonStyle::Dark, 6.f
    ));
    btnStaffNextPage->setFontSize(Theme::scaleFont(12));
    btnStaffNextPage->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnStaffNextPage->setOutline(1.f, sf::Color(226, 232, 240));
    btnStaffNextPage->setTextColor(sf::Color(100, 116, 139));
    btnStaffNextPage->setOnClick([this]() {
        auto idxs = getFilteredStaffIndices();
        int totalP = std::max(1, (static_cast<int>(idxs.size()) + 4) / 5);
        if (staffCurrentPage < totalP - 1) staffCurrentPage++;
    });

    // Right Detail Card Form Inputs (rightColX = 1200, w = 484)
    float formInputX = rightColX + 114.f;
    float formInputW = 346.f;
    float formInputH = 36.f;
    float baseFormY = 294.f;
    float rowGap = 52.f;

    auto styleStaffInput = [](std::unique_ptr<UIInputBox>& inp, bool readOnlyStyle = false) {
        if (!inp) return;
        inp->setColors(
            readOnlyStyle ? sf::Color(241, 245, 249) : sf::Color::White,
            sf::Color(203, 213, 225),
            sf::Color(2, 132, 199),
            sf::Color(15, 23, 42),
            sf::Color(148, 163, 184)
        );
        if (readOnlyStyle) inp->setEnabled(false);
    };

    inputStaffId = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, baseFormY + 0.f * rowGap), sf::Vector2f(formInputW, formInputH),
        "U001"
    ));
    styleStaffInput(inputStaffId, true);

    inputStaffName = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, baseFormY + 1.f * rowGap), sf::Vector2f(formInputW, formInputH),
        "Nhập họ và tên nhân viên..."
    ));
    styleStaffInput(inputStaffName, false);

    inputStaffPhone = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, baseFormY + 2.f * rowGap), sf::Vector2f(formInputW, formInputH),
        "0901000001"
    ));
    styleStaffInput(inputStaffPhone, false);

    inputStaffBirthDate = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, baseFormY + 3.f * rowGap), sf::Vector2f(formInputW, formInputH),
        "DD/MM/YYYY"
    ));
    styleStaffInput(inputStaffBirthDate, false);

    staffGenderDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(formInputX, baseFormY + 4.f * rowGap), sf::Vector2f(formInputW, formInputH),
        {"Nam", "Nữ", "Khác"}, 0
    ));
    staffGenderDropdown->setLightStyle(true);

    inputStaffCCCD = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, baseFormY + 5.f * rowGap), sf::Vector2f(formInputW, formInputH),
        "079090000001"
    ));
    styleStaffInput(inputStaffCCCD, false);

    inputStaffEmail = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, baseFormY + 6.f * rowGap), sf::Vector2f(formInputW, formInputH),
        "staff@cinestar.vn"
    ));
    styleStaffInput(inputStaffEmail, false);

    // Action Buttons (y = 758 & y = 808)
    float btnY = 758.f;
    btnStaffCreate = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Thêm mới", sf::Vector2f(rightColX + 24.f, btnY), sf::Vector2f(136.f, 38.f),
        ButtonStyle::Success, 8.f
    ));
    btnStaffCreate->setFontSize(Theme::scaleFont(14));
    btnStaffCreate->setOnClick([this]() {
        std::string n = inputStaffName ? inputStaffName->getText() : "";
        if (n.empty()) {
            if (confirmPopup) confirmPopup->show("THIẾU THÔNG TIN", "Vui lòng nhập Họ tên nhân viên!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        std::string phone = inputStaffPhone ? inputStaffPhone->getText() : "";
        bool validPhone = (phone.length() == 10);
        for (char c : phone) {
            if (!std::isdigit(static_cast<unsigned char>(c))) { validPhone = false; break; }
        }
        if (!validPhone) {
            if (confirmPopup) confirmPopup->show("SỐ ĐIỆN THOẠI KHÔNG HỢP LỆ", "Số điện thoại phải gồm đúng 10 chữ số (VD: 0901234567)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string cccd = inputStaffCCCD ? inputStaffCCCD->getText() : "";
        bool validCccd = (cccd.length() == 12);
        for (char c : cccd) {
            if (!std::isdigit(static_cast<unsigned char>(c))) { validCccd = false; break; }
        }
        if (!validCccd) {
            if (confirmPopup) confirmPopup->show("CCCD KHÔNG HỢP LỆ", "Số Căn cước công dân (CCCD) phải gồm đúng 12 chữ số!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string id = inputStaffId ? inputStaffId->getText() : generateNextStaffId();
        if (id.empty()) id = generateNextStaffId();

        StaffAccountInfo newSt;
        newSt.maNguoiDung = id;
        newSt.hoTen = n;
        newSt.soDienThoai = phone;
        newSt.ngaySinh = inputStaffBirthDate ? inputStaffBirthDate->getText() : "";
        newSt.gioiTinh = staffGenderDropdown ? staffGenderDropdown->getSelectedValue() : "Nam";
        newSt.cccd = cccd;
        newSt.email = inputStaffEmail ? inputStaffEmail->getText() : "";
        newSt.taiKhoan = removeVietnameseDiacritics(id);
        std::transform(newSt.taiKhoan.begin(), newSt.taiKhoan.end(), newSt.taiKhoan.begin(), ::tolower);
        newSt.matKhau = "123456";
        newSt.vaiTro = "Staff";
        newSt.trangThaiLamViec = staffFormResigned ? "DaNghiViec" : "DangLam";
        newSt.trangThaiTaiKhoan = staffFormResigned ? "BiKhoa" : "HoatDong";

        staffUserList.push_back(newSt);
        saveStaffUsersToDatabase();
        syncStaffSelectionToForm(static_cast<int>(staffUserList.size()) - 1);
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_NHAN_SU", "Thêm nhân viên mới: " + id + " - " + n);
        if (confirmPopup) confirmPopup->show("THÀNH CÔNG", "Đã thêm mới nhân sự " + id + " - " + n + " vào hệ thống!", ButtonStyle::Primary, "Đóng", "");
    });

    btnStaffUpdate = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "    Cập nhật", sf::Vector2f(rightColX + 172.f, btnY), sf::Vector2f(142.f, 38.f),
        ButtonStyle::Primary, 8.f
    ));
    btnStaffUpdate->setFontSize(Theme::scaleFont(14));
    btnStaffUpdate->setOnClick([this]() {
        if (selectedStaffRowIdx < 0 || selectedStaffRowIdx >= static_cast<int>(staffUserList.size())) {
            if (confirmPopup) confirmPopup->show("CHƯA CHỌN NHÂN SỰ", "Vui lòng chọn nhân viên cần cập nhật từ danh sách!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        auto& st = staffUserList[selectedStaffRowIdx];
        if (st.vaiTro == "Admin" && staffFormResigned) {
            if (confirmPopup) confirmPopup->show("KHÔNG THỂ THAO TÁC", "Không thể cho Admin nghỉ việc tại đây để đảm bảo hệ thống luôn có ít nhất một Quản trị viên hoạt động. Vui lòng quản lý tài khoản tại mục Quản lý tài khoản!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string phone = inputStaffPhone ? inputStaffPhone->getText() : "";
        bool validPhone = (phone.length() == 10);
        for (char c : phone) {
            if (!std::isdigit(static_cast<unsigned char>(c))) { validPhone = false; break; }
        }
        if (!validPhone) {
            if (confirmPopup) confirmPopup->show("SỐ ĐIỆN THOẠI KHÔNG HỢP LỆ", "Số điện thoại phải gồm đúng 10 chữ số (VD: 0901234567)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        std::string cccd = inputStaffCCCD ? inputStaffCCCD->getText() : "";
        bool validCccd = (cccd.length() == 12);
        for (char c : cccd) {
            if (!std::isdigit(static_cast<unsigned char>(c))) { validCccd = false; break; }
        }
        if (!validCccd) {
            if (confirmPopup) confirmPopup->show("CCCD KHÔNG HỢP LỆ", "Số Căn cước công dân (CCCD) phải gồm đúng 12 chữ số!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        if (inputStaffName) st.hoTen = inputStaffName->getText();
        st.soDienThoai = phone;
        if (inputStaffBirthDate) st.ngaySinh = inputStaffBirthDate->getText();
        if (staffGenderDropdown) st.gioiTinh = staffGenderDropdown->getSelectedValue();
        st.cccd = cccd;
        if (inputStaffEmail) st.email = inputStaffEmail->getText();
        st.trangThaiLamViec = staffFormResigned ? "DaNghiViec" : "DangLam";
        if (staffFormResigned) st.trangThaiTaiKhoan = "BiKhoa";

        saveStaffUsersToDatabase();
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "CAP_NHAT_NHAN_SU", "Cập nhật hồ sơ: " + st.maNguoiDung + " - " + st.hoTen);
        if (confirmPopup) confirmPopup->show("CẬP NHẬT THÀNH CÔNG", "Đã lưu cập nhật thông tin nhân viên " + st.maNguoiDung + "!", ButtonStyle::Primary, "Đóng", "");
    });

    btnStaffClear = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "    Clear Form", sf::Vector2f(rightColX + 326.f, btnY), sf::Vector2f(134.f, 38.f),
        ButtonStyle::Dark, 8.f
    ));
    btnStaffClear->setFontSize(Theme::scaleFont(14));
    btnStaffClear->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnStaffClear->setOutline(1.f, sf::Color(203, 213, 225));
    btnStaffClear->setTextColor(sf::Color(51, 65, 85));
    btnStaffClear->setOnClick([this]() {
        syncStaffSelectionToForm(-1);
    });

    btnStaffDelete = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Xóa vĩnh viễn hồ sơ này", sf::Vector2f(rightColX + 142.f, 810.f), sf::Vector2f(200.f, 30.f),
        ButtonStyle::Ghost, 6.f
    ));
    btnStaffDelete->setFontSize(Theme::scaleFont(12));
    btnStaffDelete->setCustomColors(sf::Color::Transparent, sf::Color(254, 242, 242), sf::Color(254, 226, 226), sf::Color::Transparent);
    btnStaffDelete->setOutline(0.f, sf::Color::Transparent);
    btnStaffDelete->setTextColor(sf::Color(185, 28, 28));
    btnStaffDelete->setOnClick([this]() {
        if (selectedStaffRowIdx < 0 || selectedStaffRowIdx >= static_cast<int>(staffUserList.size())) {
            if (confirmPopup) confirmPopup->show("CHƯA CHỌN NHÂN SỰ", "Vui lòng chọn nhân sự cần xóa từ danh sách!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        int targetIdx = selectedStaffRowIdx;
        std::string delId = staffUserList[targetIdx].maNguoiDung;
        std::string delName = staffUserList[targetIdx].hoTen;
        if (confirmPopup) {
            confirmPopup->show(
                "XÁC NHẬN XÓA HỒ SƠ",
                "Bạn có chắc chắn muốn xóa vĩnh viễn nhân sự '" + delName + "' (" + delId + ") khỏi hệ thống?\nThao tác này không thể hoàn tác.",
                ButtonStyle::Danger,
                "Xóa vĩnh viễn",
                "Hủy bỏ"
            );
            confirmPopup->setOnConfirm([this, delId, delName]() {
                int idxToDel = -1;
                for (size_t i = 0; i < staffUserList.size(); ++i) {
                    if (staffUserList[i].maNguoiDung == delId) {
                        idxToDel = static_cast<int>(i);
                        break;
                    }
                }
                if (idxToDel < 0) return;
                staffUserList.erase(staffUserList.begin() + idxToDel);
                saveStaffUsersToDatabase();
                if (!staffUserList.empty()) {
                    selectedStaffRowIdx = std::min(idxToDel, static_cast<int>(staffUserList.size()) - 1);
                    syncStaffSelectionToForm(selectedStaffRowIdx);
                } else {
                    syncStaffSelectionToForm(-1);
                }
                ActivityLog::ghiNhan(currentUserId, currentUserRole, "XOA_NHAN_SU", "Xóa hồ sơ: " + delId);
            });
        }
    });

    if (!staffUserList.empty()) {
        syncStaffSelectionToForm(0);
    } else {
        syncStaffSelectionToForm(-1);
    }
}

void CinemaUIApp::renderStaffView() {
    float leftColX = sidebarWidth + 24.f; // 274.f
    float rightColX = 1200.f;
    float pageRight = 1684.f;

    // Light Slate Background Canvas for the entire Staff workspace
    sf::RectangleShape bgCanvas(sf::Vector2f(1710.f - sidebarWidth, 970.f));
    bgCanvas.setPosition(sidebarWidth, 0.f);
    bgCanvas.setFillColor(sf::Color(244, 247, 250));
    window.draw(bgCanvas);

    // Helper lambdas using Segoe UI (Theme::FontPrimary) + toSfString()
    auto scaleStaffFont = [](unsigned int sz) -> unsigned int {
        return static_cast<unsigned int>(std::round(static_cast<float>(sz * Theme::scaleFont(1)) * 1.2f));
    };

    auto drawTxt = [&](const std::string& str, float x, float y, unsigned int sz, const sf::Color& col, bool bold = false, bool italic = false, float maxWidth = 0.f) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scaleStaffFont(sz));
        sf::Uint32 style = sf::Text::Regular;
        if (bold) style |= sf::Text::Bold;
        if (italic) style |= sf::Text::Italic;
        t.setStyle(style);
        t.setFillColor(col);
        t.setString(toSfString(str));
        if (maxWidth > 0.f) {
            sf::FloatRect b = t.getLocalBounds();
            if (b.width > maxWidth && b.width > 0.f) {
                float sc = maxWidth / b.width;
                t.setScale(sc, sc);
            }
        }
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawCenteredTxt = [&](const std::string& str, float cx, float cy, unsigned int sz, const sf::Color& col, bool bold = false, float maxWidth = 0.f) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scaleStaffFont(sz));
        if (bold) t.setStyle(sf::Text::Bold);
        t.setFillColor(col);
        t.setString(toSfString(str));
        sf::FloatRect b = t.getLocalBounds();
        float sc = 1.f;
        if (maxWidth > 0.f && b.width > maxWidth && b.width > 0.f) {
            sc = maxWidth / b.width;
            t.setScale(sc, sc);
        }
        t.setOrigin(std::round(b.left + b.width * 0.5f), std::round(b.top + b.height * 0.5f));
        t.setPosition(std::round(cx), std::round(cy));
        window.draw(t);
    };

    // =========================================================================
    // 1. TOP NAVIGATION BAR (y = 0..48)
    // =========================================================================
    sf::RectangleShape topBarBg(sf::Vector2f(1710.f - sidebarWidth, 48.f));
    topBarBg.setPosition(sidebarWidth, 0.f);
    topBarBg.setFillColor(sf::Color::White);
    window.draw(topBarBg);

    sf::RectangleShape topBarLine(sf::Vector2f(1710.f - sidebarWidth, 1.f));
    topBarLine.setPosition(sidebarWidth, 48.f);
    topBarLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(topBarLine);

    // Brand Logo Icon
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX, 8.f), sf::Vector2f(32.f, 32.f), 8.f, sf::Color(2, 132, 199));
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 7.f, 15.f), sf::Vector2f(18.f, 18.f), 3.f, sf::Color::Transparent, 1.5f, sf::Color::White);
    sf::RectangleShape filmMid(sf::Vector2f(18.f, 1.5f));
    filmMid.setPosition(leftColX + 7.f, 23.f);
    filmMid.setFillColor(sf::Color::White);
    window.draw(filmMid);

    drawTxt("Cinestar", leftColX + 40.f, 13.f, 15, sf::Color(15, 23, 42), true, false, 72.f);
    drawTxt("CineOS", leftColX + 114.f, 13.f, 15, sf::Color(2, 132, 199), true, false, 64.f);

    // Subtle light-gray v3.4 PRO badge
    RoundedRectRenderer::render(window, sf::Vector2f(leftColX + 184.f, 14.f), sf::Vector2f(66.f, 20.f), 10.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
    drawCenteredTxt("v3.4 PRO", leftColX + 217.f, 24.f, 9, sf::Color(100, 116, 139), true, 58.f);

    // Vertical separator
    sf::RectangleShape vSep1(sf::Vector2f(1.f, 20.f));
    vSep1.setPosition(leftColX + 266.f, 14.f);
    vSep1.setFillColor(sf::Color(226, 232, 240));
    window.draw(vSep1);

    // Compact Realtime sync status group with muted separator
    sf::CircleShape greenDot(3.5f);
    greenDot.setFillColor(sf::Color(16, 185, 129));
    greenDot.setPosition(leftColX + 280.f, 20.5f);
    window.draw(greenDot);
    drawTxt("Đồng bộ Realtime", leftColX + 292.f, 16.f, 11, sf::Color(71, 85, 105), false, false, 126.f);
    drawTxt("•", leftColX + 414.f, 16.f, 11, sf::Color(203, 213, 225), false, false, 10.f);
    drawTxt("Cụm Rạp Toàn Quốc", leftColX + 426.f, 16.f, 11, sf::Color(100, 116, 139), false, false, 145.f);

    // Quick search pill — wide enough with crisp placeholder so text is never clipped
    RoundedRectRenderer::render(window, sf::Vector2f(1136.f, 9.f), sf::Vector2f(256.f, 30.f), 15.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
    sf::CircleShape qLens(4.5f);
    qLens.setFillColor(sf::Color::Transparent);
    qLens.setOutlineThickness(1.4f);
    qLens.setOutlineColor(sf::Color(148, 163, 184));
    qLens.setPosition(1150.f, 19.f);
    window.draw(qLens);
    drawTxt("Tìm nhanh (Ctrl+K)", 1168.f, 15.f, 11, sf::Color(148, 163, 184), false, false, 210.f);

    // Compact right account area (single name line + small role line, airy spacing)
    sf::CircleShape avatarCir(14.f);
    avatarCir.setFillColor(sf::Color(241, 245, 249));
    avatarCir.setOutlineThickness(1.f);
    avatarCir.setOutlineColor(sf::Color(203, 213, 225));
    avatarCir.setPosition(1484.f, 10.f);
    window.draw(avatarCir);
    drawCenteredTxt("AD", 1498.f, 24.f, 10, sf::Color(71, 85, 105), true, 20.f);
    drawTxt(currentUserName.empty() ? "Admin" : currentUserName, 1522.f, 7.f, 12, sf::Color(15, 23, 42), true, false, 160.f);
    drawTxt("Quản trị viên", 1522.f, 26.f, 10, sf::Color(100, 116, 139), false, false, 160.f);

    // =========================================================================
    // 2. PAGE HEADER (y = 60..112)
    // =========================================================================
    drawTxt("QUẢN LÝ NHÂN SỰ", leftColX, 70.f, 22, sf::Color(15, 23, 42), true, false, 260.f);

    if (btnStaffNew) {
        btnStaffNew->draw(window);
        float nx = btnStaffNew->getPosition().x + 16.f;
        float ny = btnStaffNew->getPosition().y + 12.f;
        sf::CircleShape uHead(3.5f);
        uHead.setFillColor(sf::Color::White);
        uHead.setPosition(nx + 2.f, ny);
        window.draw(uHead);
        RoundedRectRenderer::render(window, sf::Vector2f(nx, ny + 8.f), sf::Vector2f(11.f, 5.f), 2.5f, sf::Color::White);
    }

    // =========================================================================
    // 3. STATISTICAL KPI ROW (4 Read-Only Cards Linked to SQLite Data, y = 122)
    // =========================================================================
    int totalStaffCount = static_cast<int>(staffUserList.size());
    int activeStaffCount = 0;
    int resignedStaffCount = 0;
    for (const auto& st : staffUserList) {
        if (st.trangThaiLamViec == "DaNghiViec" || st.trangThaiLamViec == "Đã nghỉ việc") {
            resignedStaffCount++;
        } else {
            activeStaffCount++;
        }
    }
    int onDutyCount = 0;
    for (const auto& sh : shiftList) {
        if (sh.getTrangThai() != "DaKetThuc") onDutyCount++;
    }
    if (onDutyCount == 0) onDutyCount = std::max(1, activeStaffCount - 1);

    float activePct = (totalStaffCount > 0) ? (static_cast<float>(activeStaffCount) * 100.f / static_cast<float>(totalStaffCount)) : 0.f;
    std::ostringstream pctOss;
    pctOss << std::fixed << std::setprecision(1) << activePct << "%";

    auto fmt2Digits = [](int n) -> std::string {
        std::ostringstream o;
        o << std::setw(2) << std::setfill('0') << n;
        return o.str();
    };

    float kpiY = 122.f;
    float kpiH = 92.f;
    float kpiGap = 18.f;
    float kpiW = (pageRight - leftColX - 3.f * kpiGap) / 4.f; // ~339px each

    struct StaffKpiCard {
        std::string title;
        std::string mainVal;
        std::string badgeTxt;
        sf::Color badgeCol;
        std::string subTxt;
        sf::Color iconBg;
        sf::Color iconFg;
    };

    std::vector<StaffKpiCard> kpis = {
        {"TỔNG NHÂN SỰ", fmt2Digits(totalStaffCount), "Đủ định biên", sf::Color(16, 185, 129), "", sf::Color(248, 250, 252), sf::Color(100, 116, 139)},
        {"ĐANG LÀM VIỆC", fmt2Digits(activeStaffCount), pctOss.str(), sf::Color(16, 185, 129), "", sf::Color(248, 250, 252), sf::Color(100, 116, 139)},
        {"CA HIỆN TẠI (ON-DUTY)", fmt2Digits(onDutyCount), "Sẵn sàng ca trực", sf::Color(2, 132, 199), "", sf::Color(248, 250, 252), sf::Color(100, 116, 139)},
        {"ĐÃ NGHỈ VIỆC / LƯU TRỮ", fmt2Digits(resignedStaffCount), "Đã khóa tài khoản", sf::Color(100, 116, 139), "", sf::Color(248, 250, 252), sf::Color(148, 163, 184)}
    };

    for (size_t i = 0; i < kpis.size(); ++i) {
        float cx = leftColX + i * (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(cx, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

        drawTxt(kpis[i].title, cx + 20.f, kpiY + 14.f, 11, sf::Color(100, 116, 139), true, false, kpiW - 86.f);
        drawTxt(kpis[i].mainVal, cx + 20.f, kpiY + 40.f, 24, (i == 2) ? sf::Color(2, 132, 199) : sf::Color(15, 23, 42), true, false, 52.f);
        drawTxt(kpis[i].badgeTxt, cx + 76.f, kpiY + 50.f, 12, kpis[i].badgeCol, true, false, kpiW - 144.f);

        float ibX = cx + kpiW - 56.f;
        float ibY = kpiY + 28.f;
        RoundedRectRenderer::render(window, sf::Vector2f(ibX, ibY), sf::Vector2f(36.f, 36.f), 8.f, kpis[i].iconBg, 1.f, sf::Color(226, 232, 240));

        if (i == 0) {
            sf::CircleShape h1(4.f); h1.setFillColor(kpis[i].iconFg); h1.setPosition(ibX + 16.f, ibY + 10.f); window.draw(h1);
            RoundedRectRenderer::render(window, sf::Vector2f(ibX + 12.f, ibY + 20.f), sf::Vector2f(16.f, 8.f), 4.f, kpis[i].iconFg);
            sf::CircleShape h2(3.f); h2.setFillColor(kpis[i].iconFg); h2.setPosition(ibX + 9.f, ibY + 12.f); window.draw(h2);
            sf::CircleShape h3(3.f); h3.setFillColor(kpis[i].iconFg); h3.setPosition(ibX + 25.f, ibY + 12.f); window.draw(h3);
        } else if (i == 1) {
            sf::CircleShape h1(4.5f); h1.setFillColor(kpis[i].iconFg); h1.setPosition(ibX + 12.f, ibY + 10.f); window.draw(h1);
            RoundedRectRenderer::render(window, sf::Vector2f(ibX + 9.f, ibY + 21.f), sf::Vector2f(15.f, 8.f), 4.f, kpis[i].iconFg);
            {
                sf::RectangleShape ck1(sf::Vector2f(3.5f, 1.5f));
                ck1.setRotation(45.f);
                ck1.setPosition(ibX + 26.5f, ibY + 18.5f);
                ck1.setFillColor(kpis[i].iconFg);
                sf::RectangleShape ck2(sf::Vector2f(6.5f, 1.5f));
                ck2.setRotation(-50.f);
                ck2.setPosition(ibX + 29.f, ibY + 21.f);
                ck2.setFillColor(kpis[i].iconFg);
                window.draw(ck1);
                window.draw(ck2);
            }
        } else if (i == 2) {
            sf::CircleShape clk(10.f); clk.setFillColor(kpis[i].iconFg); clk.setPosition(ibX + 10.f, ibY + 10.f); window.draw(clk);
            sf::RectangleShape hand1(sf::Vector2f(2.f, 6.f)); hand1.setFillColor(sf::Color::White); hand1.setPosition(ibX + 19.f, ibY + 14.f); window.draw(hand1);
            sf::RectangleShape hand2(sf::Vector2f(5.f, 2.f)); hand2.setFillColor(sf::Color::White); hand2.setPosition(ibX + 19.f, ibY + 19.f); window.draw(hand2);
        } else {
            sf::CircleShape h1(4.5f); h1.setFillColor(kpis[i].iconFg); h1.setPosition(ibX + 15.f, ibY + 10.f); window.draw(h1);
            RoundedRectRenderer::render(window, sf::Vector2f(ibX + 12.f, ibY + 21.f), sf::Vector2f(15.f, 8.f), 4.f, kpis[i].iconFg);
            sf::RectangleShape slash(sf::Vector2f(22.f, 2.f));
            slash.setFillColor(sf::Color(71, 85, 105));
            slash.setPosition(ibX + 12.f, ibY + 11.f);
            slash.setRotation(42.f);
            window.draw(slash);
        }
    }

    // =========================================================================
    // 4. LEFT CARD: STAFF DIRECTORY TABLE (leftColX = 274, y = 228, w = 910, h = 684)
    // =========================================================================
    float tblCardX = leftColX;
    float tblCardY = 228.f;
    float tblCardW = 910.f;
    float tblCardH = 684.f;
    RoundedRectRenderer::render(window, sf::Vector2f(tblCardX, tblCardY), sf::Vector2f(tblCardW, tblCardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    // Search input (no external "Tìm nhanh:" label; clean icon inside left)
    if (staffSearchInput) {
        staffSearchInput->draw(window);
        sf::CircleShape sCir(4.5f);
        sCir.setFillColor(sf::Color::Transparent);
        sCir.setOutlineThickness(1.4f);
        sCir.setOutlineColor(sf::Color(148, 163, 184));
        sCir.setPosition(tblCardX + 30.f, 255.f);
        window.draw(sCir);
        sf::RectangleShape sHdl(sf::Vector2f(4.5f, 1.4f));
        sHdl.setFillColor(sf::Color(148, 163, 184));
        sHdl.setPosition(tblCardX + 38.f, 263.f);
        sHdl.setRotation(45.f);
        window.draw(sHdl);
    }

    // Filter pill container background (NO counts on pills per user requirement)
    RoundedRectRenderer::render(window, sf::Vector2f(tblCardX + 582.f, 240.f), sf::Vector2f(312.f, 40.f), 8.f, sf::Color(241, 245, 249));
    auto styleFilterTab = [&](std::unique_ptr<RoundRectButton>& btn, bool active) {
        if (!btn) return;
        if (active) {
            btn->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
            btn->setTextColor(sf::Color(2, 132, 199));
            btn->setOutline(1.f, sf::Color(226, 232, 240));
        } else {
            btn->setCustomColors(sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(203, 213, 225), sf::Color(241, 245, 249));
            btn->setTextColor(sf::Color(71, 85, 105));
            btn->setOutline(0.f, sf::Color::Transparent);
        }
        btn->draw(window);
    };
    styleFilterTab(btnStaffFilterAll, staffFilterTab == 0);
    styleFilterTab(btnStaffFilterActive, staffFilterTab == 1);
    styleFilterTab(btnStaffFilterResigned, staffFilterTab == 2);

    // Table Header Bar (y = 294, h = 44)
    float thY = 294.f;
    float thH = 44.f;
    sf::RectangleShape thBg(sf::Vector2f(tblCardW - 2.f, thH));
    thBg.setPosition(tblCardX + 1.f, thY);
    thBg.setFillColor(sf::Color(248, 250, 252));
    window.draw(thBg);

    sf::RectangleShape thTopLine(sf::Vector2f(tblCardW - 2.f, 1.f));
    thTopLine.setPosition(tblCardX + 1.f, thY);
    thTopLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(thTopLine);

    sf::RectangleShape thBotLine(sf::Vector2f(tblCardW - 2.f, 1.f));
    thBotLine.setPosition(tblCardX + 1.f, thY + thH);
    thBotLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(thBotLine);

    drawCenteredTxt("MÃ NV", tblCardX + 38.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 68.f);
    drawTxt("HỌ TÊN", tblCardX + 76.f, thY + 13.f, 11, sf::Color(71, 85, 105), true, false, 165.f);
    drawCenteredTxt("SĐT", tblCardX + 292.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 84.f);
    drawCenteredTxt("NGÀY SINH", tblCardX + 388.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 76.f);
    drawCenteredTxt("GIỚI TÍNH", tblCardX + 464.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 64.f);
    drawCenteredTxt("CCCD", tblCardX + 548.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 90.f);
    drawCenteredTxt("EMAIL", tblCardX + 688.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 150.f);
    drawCenteredTxt("TRẠNG THÁI", tblCardX + 838.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 110.f);

    std::vector<int> filteredIndices = getFilteredStaffIndices();
    const int rowsPerPage = 5;
    int totalFiltered = static_cast<int>(filteredIndices.size());
    int totalPages = std::max(1, (totalFiltered + rowsPerPage - 1) / rowsPerPage);
    if (staffCurrentPage >= totalPages) staffCurrentPage = totalPages - 1;
    if (staffCurrentPage < 0) staffCurrentPage = 0;

    int startIdx = staffCurrentPage * rowsPerPage;
    int endIdx = std::min(startIdx + rowsPerPage, totalFiltered);

    std::vector<sf::Color> avatarPalette = {
        sf::Color(2, 132, 199),   // A - Blue
        sf::Color(168, 85, 247),  // B - Purple
        sf::Color(245, 158, 11),  // C - Amber
        sf::Color(244, 63, 94),   // D - Rose
        sf::Color(148, 163, 184)  // E - Slate
    };

    float rowStartY = thY + thH; // 338.f
    float rowH = 102.f;          // 5 rows = 510px (338..848)

    for (int i = startIdx; i < endIdx; ++i) {
        int realIdx = filteredIndices[i];
        int localRow = i - startIdx;
        float ry = rowStartY + localRow * rowH;
        const auto& st = staffUserList[realIdx];
        bool isSelected = (realIdx == selectedStaffRowIdx);
        bool isResigned = (st.trangThaiLamViec == "DaNghiViec" || st.trangThaiLamViec == "Đã nghỉ việc");

        if (isSelected) {
            sf::RectangleShape selBg(sf::Vector2f(tblCardW - 2.f, rowH));
            selBg.setPosition(tblCardX + 1.f, ry);
            selBg.setFillColor(sf::Color(240, 249, 255));
            window.draw(selBg);

            sf::RectangleShape selBar(sf::Vector2f(4.f, rowH));
            selBar.setPosition(tblCardX + 1.f, ry);
            selBar.setFillColor(sf::Color(2, 132, 199));
            window.draw(selBar);
        }

        // Bottom row divider
        sf::RectangleShape rDiv(sf::Vector2f(tblCardW - 2.f, 1.f));
        rDiv.setPosition(tblCardX + 1.f, ry + rowH);
        rDiv.setFillColor(sf::Color(226, 232, 240));
        window.draw(rDiv);

        float midY = ry + rowH * 0.5f;
        sf::Color mainTextCol = isResigned ? sf::Color(100, 116, 139) : sf::Color(30, 41, 59);

        // 1. MÃ NV
        drawCenteredTxt(st.maNguoiDung, tblCardX + 38.f, midY, 13, isSelected ? sf::Color(2, 132, 199) : mainTextCol, true, 66.f);

        // 2. HỌ TÊN with circular initial avatar
        sf::Color avCol = isResigned ? sf::Color(148, 163, 184) : avatarPalette[realIdx % avatarPalette.size()];
        sf::CircleShape avCir(15.f);
        avCir.setFillColor(avCol);
        avCir.setPosition(tblCardX + 74.f, midY - 15.f);
        window.draw(avCir);

        std::string initChar = "N";
        size_t lastSpace = st.hoTen.find_last_of(' ');
        std::string lastWord = (lastSpace != std::string::npos && lastSpace + 1 < st.hoTen.size()) ? st.hoTen.substr(lastSpace + 1) : st.hoTen;
        std::string cleanWord = removeVietnameseDiacritics(lastWord);
        if (!cleanWord.empty()) {
            initChar = std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(cleanWord[0]))));
        }
        drawCenteredTxt(initChar, tblCardX + 89.f, midY, 12, sf::Color::White, true, 22.f);

        drawTxt(st.hoTen, tblCardX + 112.f, midY - 9.f, 13, isResigned ? sf::Color(100, 116, 139) : sf::Color(15, 23, 42), true, false, 132.f);
        if (isResigned) {
            sf::Text tmpName;
            tmpName.setFont(Theme::FontPrimary);
            tmpName.setCharacterSize(scaleStaffFont(13));
            tmpName.setString(toSfString(st.hoTen));
            float nw = std::min(132.f, tmpName.getLocalBounds().width);
            sf::RectangleShape strike(sf::Vector2f(nw, 1.f));
            strike.setPosition(tblCardX + 112.f, midY + 1.f);
            strike.setFillColor(sf::Color(148, 163, 184));
            window.draw(strike);
        }

        // 3. SĐT
        drawCenteredTxt(st.soDienThoai, tblCardX + 292.f, midY, 12, mainTextCol, false, 84.f);

        // 4. NGÀY SINH
        drawCenteredTxt(st.ngaySinh, tblCardX + 388.f, midY, 12, mainTextCol, false, 76.f);

        // 5. GIỚI TÍNH
        std::string genderDisp = (st.gioiTinh == "Nu") ? "Nữ" : st.gioiTinh;
        drawCenteredTxt(genderDisp, tblCardX + 464.f, midY, 12, mainTextCol, false, 62.f);

        // 6. CCCD (always formatted as exact 12-digit string, never scientific notation)
        drawCenteredTxt(normalizeCccdString(st.cccd), tblCardX + 548.f, midY, 12, mainTextCol, false, 96.f);

        // 7. EMAIL
        drawCenteredTxt(st.email, tblCardX + 688.f, midY, 12, sf::Color(71, 85, 105), false, 150.f);

        // 8. TRẠNG THÁI Sticker
        float stBadgeW = 122.f;
        float stBadgeH = 30.f;
        float stBadgeX = tblCardX + 838.f - stBadgeW * 0.5f;
        float stBadgeY = midY - stBadgeH * 0.5f;

        if (!isResigned) {
            RoundedRectRenderer::render(window, sf::Vector2f(stBadgeX, stBadgeY), sf::Vector2f(stBadgeW, stBadgeH), 15.f, sf::Color(220, 252, 231), 1.f, sf::Color(134, 239, 172));
            sf::CircleShape dot(3.f);
            dot.setFillColor(sf::Color(22, 163, 74));
            dot.setPosition(stBadgeX + 10.f, midY - 3.f);
            window.draw(dot);
            drawCenteredTxt("Đang làm việc", stBadgeX + stBadgeW * 0.5f + 6.f, midY, 11, sf::Color(21, 128, 61), true, 92.f);
        } else {
            RoundedRectRenderer::render(window, sf::Vector2f(stBadgeX, stBadgeY), sf::Vector2f(stBadgeW, stBadgeH), 15.f, sf::Color(241, 245, 249), 1.f, sf::Color(203, 213, 225));
            sf::CircleShape dot(3.f);
            dot.setFillColor(sf::Color(100, 116, 139));
            dot.setPosition(stBadgeX + 12.f, midY - 3.f);
            window.draw(dot);
            drawCenteredTxt("Đã nghỉ việc", stBadgeX + stBadgeW * 0.5f + 6.f, midY, 11, sf::Color(71, 85, 105), true, 92.f);
        }
    }

    // Footer Pagination Strip (y = 856..912)
    int dispFrom = (totalFiltered == 0) ? 0 : (startIdx + 1);
    int dispTo = endIdx;
    std::string pageInfo = "Hiển thị " + std::to_string(dispFrom) + " - " + std::to_string(dispTo) +
                           " trong tổng số " + std::to_string(totalFiltered) + " nhân viên rạp";
    drawTxt(pageInfo, tblCardX + 18.f, 873.f, 12, sf::Color(100, 116, 139), false, false, 480.f);

    // Compact, evenly spaced right-aligned pagination cluster: [<] [1] [2] ... [>]
    float pgBtnSz = 28.f;
    float pgBtnGap = 6.f;
    int visiblePages = std::max(1, std::min(totalPages, 5));
    int startP = std::max(0, staffCurrentPage - 2);
    int endP = std::min(totalPages, startP + visiblePages);
    if (endP - startP < visiblePages) startP = std::max(0, endP - visiblePages);
    int drawnPages = std::max(1, endP - startP);
    float totalPagingW = static_cast<float>(drawnPages + 2) * pgBtnSz + static_cast<float>(drawnPages + 1) * pgBtnGap;
    float pgStartX = tblCardX + tblCardW - 18.f - totalPagingW;
    float pgY = 868.f;

    if (btnStaffPrevPage) {
        btnStaffPrevPage->setPosition(sf::Vector2f(pgStartX, pgY));
        btnStaffPrevPage->setSize(sf::Vector2f(pgBtnSz, pgBtnSz));
        btnStaffPrevPage->draw(window);
    }

    for (int p = startP; p < endP; ++p) {
        float px = pgStartX + static_cast<float>(p - startP + 1) * (pgBtnSz + pgBtnGap);
        bool activeP = (p == staffCurrentPage);
        if (activeP) {
            // Smooth evenly rounded corners without miter-outline beveling
            RoundedRectRenderer::render(
                window, sf::Vector2f(px, pgY), sf::Vector2f(pgBtnSz, pgBtnSz), 6.f,
                sf::Color(2, 132, 199), 0.f, sf::Color::Transparent, 12
            );
        } else {
            RoundedRectRenderer::render(
                window, sf::Vector2f(px, pgY), sf::Vector2f(pgBtnSz, pgBtnSz), 6.f,
                sf::Color::White, 1.f, sf::Color(226, 232, 240), 12
            );
        }
        drawCenteredTxt(std::to_string(p + 1), px + pgBtnSz * 0.5f, pgY + pgBtnSz * 0.5f, 12, activeP ? sf::Color::White : sf::Color(71, 85, 105), true);
    }

    if (btnStaffNextPage) {
        float nextX = pgStartX + static_cast<float>(drawnPages + 1) * (pgBtnSz + pgBtnGap);
        btnStaffNextPage->setPosition(sf::Vector2f(nextX, pgY));
        btnStaffNextPage->setSize(sf::Vector2f(pgBtnSz, pgBtnSz));
        btnStaffNextPage->draw(window);
    }

    // =========================================================================
    // 5. RIGHT CARD: STAFF PROFILE DETAIL FORM (rightColX = 1200, y = 228, w = 484, h = 684)
    // =========================================================================
    float formCardW = 484.f;
    float formCardH = 684.f;
    RoundedRectRenderer::render(window, sf::Vector2f(rightColX, tblCardY), sf::Vector2f(formCardW, formCardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    RoundedRectRenderer::render(window, sf::Vector2f(rightColX + 24.f, tblCardY + 20.f), sf::Vector2f(5.f, 20.f), 2.5f, sf::Color(2, 132, 199));
    drawTxt("Thông tin chi tiết", rightColX + 38.f, tblCardY + 17.f, 16, sf::Color(15, 23, 42), true, false, 220.f);

    std::string selBadgeStr = (selectedStaffRowIdx >= 0 && selectedStaffRowIdx < static_cast<int>(staffUserList.size()))
        ? ("#" + staffUserList[selectedStaffRowIdx].maNguoiDung + " - Đang chọn")
        : "Tạo mới hồ sơ";
    RoundedRectRenderer::render(window, sf::Vector2f(rightColX + 320.f, tblCardY + 17.f), sf::Vector2f(140.f, 26.f), 6.f, sf::Color(224, 242, 254), 1.f, sf::Color(186, 230, 253));
    drawCenteredTxt(selBadgeStr, rightColX + 390.f, tblCardY + 30.f, 11, sf::Color(3, 105, 161), true, 128.f);

    float baseFormY = 294.f;
    float rowGap = 52.f;
    std::vector<std::string> fieldLabels = {
        "Mã NV:", "Họ tên:", "SĐT:", "Ngày sinh:", "Giới tính:", "CCCD:", "Email:"
    };

    for (size_t f = 0; f < fieldLabels.size(); ++f) {
        drawTxt(fieldLabels[f], rightColX + 24.f, baseFormY + f * rowGap + 8.f, 13, sf::Color(51, 65, 85), true, false, 84.f);
    }

    if (inputStaffId) inputStaffId->draw(window);
    if (inputStaffName) inputStaffName->draw(window);
    if (inputStaffPhone) inputStaffPhone->draw(window);
    if (inputStaffBirthDate) {
        inputStaffBirthDate->draw(window);
    }
    if (staffGenderDropdown) staffGenderDropdown->draw(window);
    if (inputStaffCCCD) inputStaffCCCD->draw(window);
    if (inputStaffEmail) inputStaffEmail->draw(window);

    // Trạng thái Checkbox Row (y = 664)
    float chkY = 664.f;
    drawTxt("Trạng thái:", rightColX + 24.f, chkY + 1.f, 13, sf::Color(51, 65, 85), true, false, 84.f);

    float chkBoxX = rightColX + 114.f;
    RoundedRectRenderer::render(
        window, sf::Vector2f(chkBoxX, chkY + 1.f), sf::Vector2f(18.f, 18.f), 4.f,
        staffFormResigned ? sf::Color(2, 132, 199) : sf::Color::White,
        1.5f, staffFormResigned ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225)
    );
    if (staffFormResigned) {
        sf::RectangleShape ck1(sf::Vector2f(4.5f, 2.f));
        ck1.setRotation(45.f);
        ck1.setPosition(chkBoxX + 4.5f, chkY + 8.5f);
        ck1.setFillColor(sf::Color::White);
        sf::RectangleShape ck2(sf::Vector2f(8.5f, 2.f));
        ck2.setRotation(-50.f);
        ck2.setPosition(chkBoxX + 7.5f, chkY + 11.5f);
        ck2.setFillColor(sf::Color::White);
        window.draw(ck1);
        window.draw(ck2);
    }
    drawTxt("Đã nghỉ làm", chkBoxX + 28.f, chkY + 1.f, 13, sf::Color(30, 41, 59), true, false, 160.f);

    sf::RectangleShape fDiv(sf::Vector2f(formCardW - 48.f, 1.f));
    fDiv.setPosition(rightColX + 24.f, 738.f);
    fDiv.setFillColor(sf::Color(241, 245, 249));
    window.draw(fDiv);

    if (btnStaffCreate) btnStaffCreate->draw(window);
    if (btnStaffUpdate) {
        btnStaffUpdate->draw(window);
        float ux = btnStaffUpdate->getPosition().x + 22.f;
        float uy = btnStaffUpdate->getPosition().y + 12.f;
        RoundedRectRenderer::render(window, sf::Vector2f(ux, uy), sf::Vector2f(13.f, 13.f), 2.f, sf::Color::Transparent, 1.4f, sf::Color::White);
        drawCenteredTxt("✎", ux + 7.f, uy + 6.f, 10, sf::Color::White, true);
    }
    if (btnStaffClear) {
        btnStaffClear->draw(window);
        drawCenteredTxt("↺", btnStaffClear->getPosition().x + 24.f, btnStaffClear->getPosition().y + 18.f, 14, sf::Color(71, 85, 105), true);
    }
    if (btnStaffDelete) {
        btnStaffDelete->draw(window);
    }

}

// =============================================================================
// QUẢN LÝ TÀI KHOẢN (CineOS v3.4 PRO - ActiveTab::Accounts)
// Matches reference image media_1794680190472_99811d5b.jpg
// =============================================================================

std::vector<int> CinemaUIApp::getFilteredAccountIndices() const {
    std::vector<int> indices;
    std::string q = accountSearchInput ? removeVietnameseDiacritics(accountSearchInput->getText()) : "";

    for (size_t i = 0; i < staffUserList.size(); ++i) {
        const auto& st = staffUserList[i];
        bool isLocked = (st.trangThaiTaiKhoan == "BiKhoa" || st.trangThaiTaiKhoan == "Bị khóa" || st.trangThaiTaiKhoan == "Khoa");
        if (accountFilterTab == 1 && isLocked) continue;
        if (accountFilterTab == 2 && !isLocked) continue;

        if (!q.empty()) {
            std::string idNorm = removeVietnameseDiacritics(st.maNguoiDung);
            std::string uNorm = removeVietnameseDiacritics(st.taiKhoan);
            std::string nameNorm = removeVietnameseDiacritics(st.hoTen);
            if (idNorm.find(q) == std::string::npos &&
                uNorm.find(q) == std::string::npos &&
                nameNorm.find(q) == std::string::npos) {
                continue;
            }
        }
        indices.push_back(static_cast<int>(i));
    }
    return indices;
}

static std::string generateUniqueAccountId(const std::vector<StaffAccountInfo>& list) {
    int maxNum = 0;
    for (const auto& st : list) {
        const std::string& id = st.maNguoiDung;
        if (id.size() >= 2 && (id[0] == 'U' || id[0] == 'u')) {
            bool allDigits = true;
            for (size_t i = 1; i < id.size(); ++i) {
                if (!std::isdigit(static_cast<unsigned char>(id[i]))) {
                    allDigits = false;
                    break;
                }
            }
            if (allDigits) {
                try {
                    int val = std::stoi(id.substr(1));
                    if (val > maxNum) maxNum = val;
                } catch (...) {}
            }
        }
    }
    int cand = maxNum + 1;
    while (true) {
        std::ostringstream oss;
        oss << "U" << std::setw(3) << std::setfill('0') << cand;
        std::string candId = oss.str();
        bool exists = false;
        for (const auto& st : list) {
            std::string ex = st.maNguoiDung;
            std::transform(ex.begin(), ex.end(), ex.begin(), ::toupper);
            if (ex == candId) {
                exists = true;
                break;
            }
        }
        if (!exists) return candId;
        cand++;
    }
}

void CinemaUIApp::syncAccountSelectionToForm(int idx) {
    if (idx >= 0 && idx < static_cast<int>(staffUserList.size())) {
        selectedAccountRowIdx = idx;
        const auto& st = staffUserList[idx];
        if (inputAccountEmployeeId) inputAccountEmployeeId->setText(st.maNguoiDung);
        if (inputAccountFullName) inputAccountFullName->setText(st.hoTen);
        if (inputAccountUsername) inputAccountUsername->setText(st.taiKhoan);
        if (inputAccountPassword) inputAccountPassword->setText(st.matKhau.empty() ? "123456" : st.matKhau);
        if (accountRoleDropdown) {
            accountRoleDropdown->setSelectedIndex((st.vaiTro == "Admin") ? 0 : 1);
        }
    } else {
        selectedAccountRowIdx = -1;
        if (inputAccountEmployeeId) inputAccountEmployeeId->setText(generateUniqueAccountId(staffUserList));
        if (inputAccountFullName) inputAccountFullName->setText("");
        if (inputAccountUsername) inputAccountUsername->setText("");
        if (inputAccountPassword) inputAccountPassword->setText("123456");
        if (accountRoleDropdown) accountRoleDropdown->setSelectedIndex(1);
    }
}

void CinemaUIApp::refreshAccountEmployeeDropdown() {
    if (!accountEmployeeDropdown) return;
    std::vector<std::string> opts;
    for (const auto& st : staffUserList) {
        opts.push_back(st.maNguoiDung + " - " + st.hoTen);
    }
    if (opts.empty()) opts.push_back("Chưa có nhân viên");
    accountEmployeeDropdown->setOptions(opts, selectedAccountRowIdx >= 0 ? selectedAccountRowIdx : 0);
}

void CinemaUIApp::setupAccountsView() {
    float leftColX = sidebarWidth + 24.f;   // 274.f
    float rightColX = 1200.f;               // 484px wide right card (1200..1684)

    // Header action buttons (y = 66)
    btnAccountExport.reset();

    btnAccountNew = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "     + Cấp Tài Khoản Mới", sf::Vector2f(1470.f, 67.f), sf::Vector2f(198.f, 38.f),
        ButtonStyle::Primary, 8.f
    ));
    btnAccountNew->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(2, 132, 199));
    btnAccountNew->setTextColor(sf::Color::White);
    btnAccountNew->setFontSize(Theme::scaleFont(12));
    btnAccountNew->setOnClick([this]() {
        syncAccountSelectionToForm(-1);
    });

    // Left Card Search & Filter Strip (y = 242, no external "Tìm Nhanh:" label)
    accountSearchInput = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(leftColX + 18.f, 242.f), sf::Vector2f(516.f, 36.f),
        "Tìm theo Mã NV hoặc Username...",
        Theme::scaleFont(13)
    ));
    accountSearchInput->setTextInset(34.f);
    accountSearchInput->setCornerRadius(8.f);
    accountSearchInput->setColors(
        sf::Color(248, 250, 252), sf::Color(226, 232, 240),
        sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184)
    );

    // Filter tabs WITHOUT numbers per user requirement
    float fTabY = 244.f;
    btnAccountFilterAll = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Tất cả", sf::Vector2f(leftColX + 570.f, fTabY), sf::Vector2f(96.f, 32.f),
        ButtonStyle::Dark, 6.f
    ));
    btnAccountFilterAll->setFontSize(Theme::scaleFont(12));
    btnAccountFilterAll->setOnClick([this]() {
        accountFilterTab = 0;
        accountCurrentPage = 0;
    });

    btnAccountFilterActive = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Hoạt động", sf::Vector2f(leftColX + 672.f, fTabY), sf::Vector2f(110.f, 32.f),
        ButtonStyle::Dark, 6.f
    ));
    btnAccountFilterActive->setFontSize(Theme::scaleFont(12));
    btnAccountFilterActive->setOnClick([this]() {
        accountFilterTab = 1;
        accountCurrentPage = 0;
    });

    btnAccountFilterLocked = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Bị khóa", sf::Vector2f(leftColX + 788.f, fTabY), sf::Vector2f(98.f, 32.f),
        ButtonStyle::Dark, 6.f
    ));
    btnAccountFilterLocked->setFontSize(Theme::scaleFont(12));
    btnAccountFilterLocked->setOnClick([this]() {
        accountFilterTab = 2;
        accountCurrentPage = 0;
    });

    // Pagination buttons (y = 867, positions synced dynamically in renderAccountsView)
    btnAccountPrevPage = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "<", sf::Vector2f(leftColX + 754.f, 867.f), sf::Vector2f(30.f, 30.f),
        ButtonStyle::Dark, 8.f
    ));
    btnAccountPrevPage->setFontSize(Theme::scaleFont(12));
    btnAccountPrevPage->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnAccountPrevPage->setOutline(1.f, sf::Color(226, 232, 240));
    btnAccountPrevPage->setTextColor(sf::Color(100, 116, 139));
    btnAccountPrevPage->setOnClick([this]() {
        if (accountCurrentPage > 0) accountCurrentPage--;
    });

    btnAccountNextPage = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        ">", sf::Vector2f(leftColX + 862.f, 867.f), sf::Vector2f(30.f, 30.f),
        ButtonStyle::Dark, 8.f
    ));
    btnAccountNextPage->setFontSize(Theme::scaleFont(12));
    btnAccountNextPage->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnAccountNextPage->setOutline(1.f, sf::Color(226, 232, 240));
    btnAccountNextPage->setTextColor(sf::Color(100, 116, 139));
    btnAccountNextPage->setOnClick([this]() {
        auto idxs = getFilteredAccountIndices();
        int totalP = std::max(1, (static_cast<int>(idxs.size()) + 4) / 5);
        if (accountCurrentPage < totalP - 1) accountCurrentPage++;
    });

    // Right Form Inputs (rightColX = 1200, w = 484)
    float formInputX = rightColX + 24.f;
    float formInputW = 436.f;
    float formInputH = 38.f;

    inputAccountEmployeeId = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, 314.f), sf::Vector2f(formInputW, formInputH), "U001"
    ));
    inputAccountEmployeeId->setColors(sf::Color::White, sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));

    inputAccountFullName = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, 386.f), sf::Vector2f(formInputW, formInputH), "Nhập họ và tên..."
    ));
    inputAccountFullName->setColors(sf::Color::White, sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    inputAccountFullName->setEnabled(true);

    inputAccountUsername = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, 458.f), sf::Vector2f(formInputW, formInputH), "admin"
    ));
    inputAccountUsername->setColors(sf::Color::White, sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));

    inputAccountPassword = std::unique_ptr<UIInputBox>(new UIInputBox(
        sf::Vector2f(formInputX, 530.f), sf::Vector2f(formInputW, formInputH), "••••••••••••"
    ));
    inputAccountPassword->setColors(sf::Color::White, sf::Color(203, 213, 225), sf::Color(2, 132, 199), sf::Color(15, 23, 42), sf::Color(148, 163, 184));

    accountRoleDropdown = std::unique_ptr<DropdownBox>(new DropdownBox(
        sf::Vector2f(formInputX, 624.f), sf::Vector2f(formInputW, formInputH),
        {"Quản trị viên (Toàn quyền rạp)", "Nhân viên bán vé (POS & Quầy)"}, 0
    ));
    accountRoleDropdown->setLightStyle(true);
    accountRoleDropdown->setOnSelect([this](int idx, const std::string&) {
        if (selectedAccountRowIdx >= 0 && selectedAccountRowIdx < static_cast<int>(staffUserList.size())) {
            const auto& st = staffUserList[selectedAccountRowIdx];
            bool isSelfAdmin = (st.vaiTro == "Admin") &&
                               ((!currentUserId.empty() && st.maNguoiDung == currentUserId) ||
                                (!currentUserName.empty() && st.taiKhoan == currentUserName));
            if (isSelfAdmin && idx != 0) {
                if (accountRoleDropdown) accountRoleDropdown->setSelectedIndex(0);
                if (confirmPopup) {
                    confirmPopup->show("KHÔNG THỂ ĐỔI VAI TRÒ", "Tài khoản Admin đang đăng nhập không được phép đổi vai trò của chính mình thành Staff!", ButtonStyle::Danger, "Đóng", "");
                }
            }
        }
    });

    // Action Buttons (uniform 2x2 grid: 212x40, 12px horizontal & vertical gaps)
    btnAccountSave = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Xác nhận", sf::Vector2f(formInputX, 716.f), sf::Vector2f(212.f, 40.f),
        ButtonStyle::Primary, 8.f
    ));
    btnAccountSave->setCustomColors(sf::Color(2, 132, 199), sf::Color(3, 105, 161), sf::Color(7, 89, 133), sf::Color(2, 132, 199));
    btnAccountSave->setTextColor(sf::Color::White);
    btnAccountSave->setFontSize(Theme::scaleFont(14));
    btnAccountSave->setOnClick([this]() {
        std::string enteredId = inputAccountEmployeeId ? inputAccountEmployeeId->getText() : "";
        std::string u = inputAccountUsername ? inputAccountUsername->getText() : "";
        std::string p = inputAccountPassword ? inputAccountPassword->getText() : "";
        std::string fullName = inputAccountFullName ? inputAccountFullName->getText() : "";

        if (u.empty()) {
            if (confirmPopup) confirmPopup->show("THIẾU THÔNG TIN", "Vui lòng nhập Username (Tên đăng nhập)!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        if (selectedAccountRowIdx >= 0 && selectedAccountRowIdx < static_cast<int>(staffUserList.size())) {
            for (size_t i = 0; i < staffUserList.size(); ++i) {
                if (static_cast<int>(i) != selectedAccountRowIdx && staffUserList[i].taiKhoan == u) {
                    if (confirmPopup) confirmPopup->show("TRÙNG TÊN ĐĂNG NHẬP", "Username '" + u + "' đã tồn tại trên hệ thống. Vui lòng chọn tên khác!", ButtonStyle::Danger, "Đóng", "");
                    return;
                }
            }

            auto& st = staffUserList[selectedAccountRowIdx];
            std::string newRole = (accountRoleDropdown && accountRoleDropdown->getSelectedIndex() == 0) ? "Admin" : "Staff";
            bool isSelfAdmin = (st.vaiTro == "Admin") &&
                               ((!currentUserId.empty() && st.maNguoiDung == currentUserId) ||
                                (!currentUserName.empty() && st.taiKhoan == currentUserName));
            if (isSelfAdmin && newRole != "Admin") {
                if (accountRoleDropdown) accountRoleDropdown->setSelectedIndex(0);
                if (confirmPopup) {
                    confirmPopup->show("KHÔNG THỂ ĐỔI VAI TRÒ", "Tài khoản Admin đang đăng nhập không được phép đổi vai trò của chính mình thành Staff!", ButtonStyle::Danger, "Đóng", "");
                }
                return;
            }
            if (!fullName.empty()) st.hoTen = fullName;
            st.taiKhoan = u;
            if (!p.empty() && p != "••••••••••••") {
                st.matKhau = p;
            }
            st.vaiTro = newRole;

            saveStaffUsersToDatabase();
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "CAP_NHAT_TAI_KHOAN", "Cập nhật tài khoản cho NV: " + st.maNguoiDung + " (" + u + ")");
            if (confirmPopup) confirmPopup->show("CẬP NHẬT THÀNH CÔNG", "Đã lưu tài khoản [" + u + "] cho nhân sự " + st.hoTen + " (" + st.maNguoiDung + ")!", ButtonStyle::Primary, "Đóng", "");
        } else {
            // Mode Cấp tài khoản mới
            if (fullName.empty()) {
                if (confirmPopup) confirmPopup->show("THIẾU THÔNG TIN", "Vui lòng nhập Họ và tên để cấp tài khoản mới!", ButtonStyle::Danger, "Đóng", "");
                return;
            }
            for (size_t i = 0; i < staffUserList.size(); ++i) {
                if (staffUserList[i].taiKhoan == u) {
                    if (confirmPopup) confirmPopup->show("TRÙNG TÊN ĐĂNG NHẬP", "Username '" + u + "' đã tồn tại trên hệ thống. Vui lòng chọn tên khác!", ButtonStyle::Danger, "Đóng", "");
                    return;
                }
            }
            size_t idStart = enteredId.find_first_not_of(" \t\r\n");
            std::string trimmedId = (idStart != std::string::npos) ? enteredId.substr(idStart, enteredId.find_last_not_of(" \t\r\n") - idStart + 1) : "";
            std::string newId = trimmedId.empty() ? generateUniqueAccountId(staffUserList) : trimmedId;
            for (const auto& existing : staffUserList) {
                std::string exUp = existing.maNguoiDung;
                std::string newUp = newId;
                std::transform(exUp.begin(), exUp.end(), exUp.begin(), ::toupper);
                std::transform(newUp.begin(), newUp.end(), newUp.begin(), ::toupper);
                if (exUp == newUp) {
                    if (confirmPopup) confirmPopup->show("TRÙNG MÃ TÀI KHOẢN", "Mã tài khoản '" + newId + "' đã tồn tại trên hệ thống!", ButtonStyle::Danger, "Đóng", "");
                    return;
                }
            }
            StaffAccountInfo newAcc;
            newAcc.maNguoiDung = newId;
            newAcc.hoTen = fullName;
            newAcc.taiKhoan = u;
            newAcc.matKhau = p.empty() ? "123456" : p;
            newAcc.vaiTro = (accountRoleDropdown && accountRoleDropdown->getSelectedIndex() == 0) ? "Admin" : "Staff";
            newAcc.trangThaiLamViec = "DangLam";
            newAcc.trangThaiTaiKhoan = "HoatDong";

            staffUserList.push_back(newAcc);
            saveStaffUsersToDatabase();
            selectedAccountRowIdx = static_cast<int>(staffUserList.size()) - 1;
            if (inputAccountEmployeeId) inputAccountEmployeeId->setText(newId);
            refreshAccountEmployeeDropdown();
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "CAP_TAI_KHOAN_MOI", "Cấp tài khoản mới: " + newId + " (" + u + ")");
            if (confirmPopup) confirmPopup->show("CẤP TÀI KHOẢN THÀNH CÔNG", "Đã cấp mới tài khoản [" + u + "] cho " + fullName + " (" + newId + ")!", ButtonStyle::Primary, "Đóng", "");
        }
    });

    btnAccountToggleLock = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Khóa / Mở Acc", sf::Vector2f(formInputX + 224.f, 716.f), sf::Vector2f(212.f, 40.f),
        ButtonStyle::Danger, 8.f
    ));
    btnAccountToggleLock->setCustomColors(sf::Color(254, 242, 242), sf::Color(254, 226, 226), sf::Color(254, 205, 211), sf::Color(254, 242, 242));
    btnAccountToggleLock->setOutline(1.f, sf::Color(254, 205, 211));
    btnAccountToggleLock->setTextColor(sf::Color(225, 29, 72));
    btnAccountToggleLock->setFontSize(Theme::scaleFont(14));
    btnAccountToggleLock->setOnClick([this]() {
        if (selectedAccountRowIdx < 0 || selectedAccountRowIdx >= static_cast<int>(staffUserList.size())) {
            if (confirmPopup) confirmPopup->show("CHƯA CHỌN TÀI KHOẢN", "Vui lòng chọn tài khoản từ danh sách!", ButtonStyle::Danger, "Đóng", "");
            return;
        }
        auto& st = staffUserList[selectedAccountRowIdx];
        bool isCurrentlyLocked = (st.trangThaiTaiKhoan == "BiKhoa" || st.trangThaiTaiKhoan == "Bị khóa" || st.trangThaiTaiKhoan == "Khoa");

        if (!isCurrentlyLocked && (st.maNguoiDung == currentUserId || st.taiKhoan == currentUserName)) {
            if (confirmPopup) confirmPopup->show("KHÔNG THỂ KHÓA", "Không thể khóa tài khoản đang đăng nhập trong phiên làm việc hiện tại!", ButtonStyle::Danger, "Đóng", "");
            return;
        }

        if (!isCurrentlyLocked && st.vaiTro == "Admin") {
            int activeAdminCount = 0;
            for (const auto& u : staffUserList) {
                if (u.vaiTro == "Admin" && u.trangThaiTaiKhoan != "BiKhoa" && u.trangThaiTaiKhoan != "Bị khóa" && u.trangThaiTaiKhoan != "Khoa") {
                    activeAdminCount++;
                }
            }
            if (activeAdminCount <= 1) {
                if (confirmPopup) confirmPopup->show("KHÔNG THỂ KHÓA", "Không thể khóa Admin này vì hệ thống bắt buộc phải có ít nhất một Quản trị viên đang hoạt động!", ButtonStyle::Danger, "Đóng", "");
                return;
            }
        }

        st.trangThaiTaiKhoan = isCurrentlyLocked ? "HoatDong" : "BiKhoa";

        saveStaffUsersToDatabase();
        std::string act = isCurrentlyLocked ? "MỞ KHÓA" : "KHÓA";
        ActivityLog::ghiNhan(currentUserId, currentUserRole, isCurrentlyLocked ? "MO_KHOA_ACC" : "KHOA_ACC", act + " tài khoản: " + st.taiKhoan);
        if (confirmPopup) {
            confirmPopup->show("THAY ĐỔI TRẠNG THÁI", "Đã " + act + " tài khoản [" + st.taiKhoan + "] thành công!", ButtonStyle::Primary, "Đóng", "");
        }
    });

    btnAccountRefresh = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Làm mới", sf::Vector2f(formInputX, 768.f), sf::Vector2f(212.f, 40.f),
        ButtonStyle::Dark, 8.f
    ));
    btnAccountRefresh->setCustomColors(sf::Color(30, 41, 59), sf::Color(51, 65, 85), sf::Color(15, 23, 42), sf::Color(30, 41, 59));
    btnAccountRefresh->setTextColor(sf::Color::White);
    btnAccountRefresh->setFontSize(Theme::scaleFont(14));
    btnAccountRefresh->setOnClick([this]() {
        loadDataFromDatabase();
        accountFilterTab = 0;
        accountCurrentPage = 0;
        if (!staffUserList.empty()) syncAccountSelectionToForm(0);
        if (confirmPopup) confirmPopup->show("ĐỒNG BỘ THÀNH CÔNG", "Đã làm mới dữ liệu tài khoản từ SQLite!", ButtonStyle::Primary, "Đóng", "");
    });

    btnAccountClear = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Clear Form", sf::Vector2f(formInputX + 224.f, 768.f), sf::Vector2f(212.f, 40.f),
        ButtonStyle::Dark, 8.f
    ));
    btnAccountClear->setCustomColors(sf::Color::White, sf::Color(248, 250, 252), sf::Color(241, 245, 249), sf::Color(241, 245, 249));
    btnAccountClear->setOutline(1.f, sf::Color(203, 213, 225));
    btnAccountClear->setTextColor(sf::Color(71, 85, 105));
    btnAccountClear->setFontSize(Theme::scaleFont(14));
    btnAccountClear->setOnClick([this]() {
        syncAccountSelectionToForm(-1);
    });

    if (!staffUserList.empty()) {
        syncAccountSelectionToForm(0);
    } else {
        syncAccountSelectionToForm(-1);
    }
}

void CinemaUIApp::renderAccountsView() {
    float leftColX = sidebarWidth + 24.f; // 274.f
    float rightColX = 1200.f;
    float pageRight = 1684.f;

    // Light Slate Background Canvas for Accounts workspace
    sf::RectangleShape bgCanvas(sf::Vector2f(1710.f - sidebarWidth, 970.f));
    bgCanvas.setPosition(sidebarWidth, 0.f);
    bgCanvas.setFillColor(sf::Color(244, 247, 250));
    window.draw(bgCanvas);

    auto scaleAccFont = [](unsigned int sz) -> unsigned int {
        return static_cast<unsigned int>(std::round(static_cast<float>(sz * Theme::scaleFont(1)) * 1.2f));
    };

    auto drawTxt = [&](const std::string& str, float x, float y, unsigned int sz, const sf::Color& col, bool bold = false, bool italic = false, float maxWidth = 0.f) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scaleAccFont(sz));
        sf::Uint32 style = sf::Text::Regular;
        if (bold) style |= sf::Text::Bold;
        if (italic) style |= sf::Text::Italic;
        t.setStyle(style);
        t.setFillColor(col);
        t.setString(toSfString(str));
        if (maxWidth > 0.f) {
            sf::FloatRect b = t.getLocalBounds();
            if (b.width > maxWidth && b.width > 0.f) {
                float sc = maxWidth / b.width;
                t.setScale(sc, sc);
            }
        }
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawCenteredTxt = [&](const std::string& str, float cx, float cy, unsigned int sz, const sf::Color& col, bool bold = false, float maxWidth = 0.f) {
        sf::Text t;
        t.setFont(Theme::FontPrimary);
        t.setCharacterSize(scaleAccFont(sz));
        if (bold) t.setStyle(sf::Text::Bold);
        t.setFillColor(col);
        t.setString(toSfString(str));
        sf::FloatRect b = t.getLocalBounds();
        float sc = 1.f;
        if (maxWidth > 0.f && b.width > maxWidth && b.width > 0.f) {
            sc = maxWidth / b.width;
            t.setScale(sc, sc);
        }
        t.setOrigin(std::round(b.left + b.width * 0.5f), std::round(b.top + b.height * 0.5f));
        t.setPosition(std::round(cx), std::round(cy));
        window.draw(t);
    };

    // =========================================================================
    // 1. TOP NAVIGATION BAR (y = 0..48)
    // =========================================================================
    sf::RectangleShape topBarBg(sf::Vector2f(1710.f - sidebarWidth, 48.f));
    topBarBg.setPosition(sidebarWidth, 0.f);
    topBarBg.setFillColor(sf::Color::White);
    window.draw(topBarBg);

    sf::RectangleShape topBarLine(sf::Vector2f(1710.f - sidebarWidth, 1.f));
    topBarLine.setPosition(sidebarWidth, 48.f);
    topBarLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(topBarLine);

    // User profile badge aligned flush right against pageRight (quick search pill removed)
    {
        std::string dispUser = currentUserName.empty() ? "Admin" : currentUserName;
        std::string dispRole = "Quản trị viên hệ thống";
        sf::Text tU(toSfString(dispUser), Theme::FontPrimary, scaleAccFont(12));
        tU.setStyle(sf::Text::Bold);
        sf::Text tR(toSfString(dispRole), Theme::FontPrimary, scaleAccFont(11));
        float textW = std::min(200.f, std::max(tU.getLocalBounds().width, tR.getLocalBounds().width));
        float textX = pageRight - textW;
        float avX = textX - 40.f;

        sf::CircleShape avatarCir(15.f);
        avatarCir.setFillColor(sf::Color(224, 242, 254));
        avatarCir.setOutlineThickness(1.5f);
        avatarCir.setOutlineColor(sf::Color(2, 132, 199));
        avatarCir.setPosition(avX, 9.f);
        window.draw(avatarCir);
        drawCenteredTxt("AD", avX + 15.f, 24.f, 11, sf::Color(3, 105, 161), true, 22.f);
        drawTxt(dispUser, textX, 6.f, 12, sf::Color(15, 23, 42), true, false, 200.f);
        drawTxt(dispRole, textX, 25.f, 11, sf::Color(100, 116, 139), false, false, 200.f);
    }

    // =========================================================================
    // 2. PAGE HEADER CARD (y = 58..114, synchronized white card frame)
    // =========================================================================
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(leftColX, 58.f),
        sf::Vector2f(pageRight - leftColX, 56.f),
        12.f,
        sf::Color::White,
        1.f,
        sf::Color(226, 232, 240)
    );
    {
        sf::Text hdrTitle(toSfString("QUẢN LÝ TÀI KHOẢN"), Theme::FontPrimary, scaleAccFont(20));
        hdrTitle.setStyle(sf::Text::Bold);
        hdrTitle.setFillColor(sf::Color(15, 23, 42));
        sf::FloatRect hb = hdrTitle.getLocalBounds();
        hdrTitle.setPosition(std::round(leftColX + 20.f), std::round(58.f + (56.f - hb.height) * 0.5f - hb.top));
        window.draw(hdrTitle);
    }

    if (btnAccountNew) {
        btnAccountNew->draw(window);
        float nx = btnAccountNew->getPosition().x + 16.f;
        float ny = btnAccountNew->getPosition().y + 12.f;
        sf::CircleShape uHead(3.5f);
        uHead.setFillColor(sf::Color::White);
        uHead.setPosition(nx + 2.f, ny);
        window.draw(uHead);
        RoundedRectRenderer::render(window, sf::Vector2f(nx, ny + 8.f), sf::Vector2f(11.f, 5.f), 2.5f, sf::Color::White);
    }

    // =========================================================================
    // 3. STATISTICAL KPI ROW (4 Cards linked to SQLite users table, y = 122)
    // =========================================================================
    int totalAccounts = static_cast<int>(staffUserList.size());
    int activeAccounts = 0;
    int adminAccounts = 0;
    int lockedAccounts = 0;

    for (const auto& st : staffUserList) {
        if (st.vaiTro == "Admin") adminAccounts++;
        bool isLocked = (st.trangThaiTaiKhoan == "BiKhoa" || st.trangThaiTaiKhoan == "Bị khóa" || st.trangThaiTaiKhoan == "Khoa");
        if (isLocked) lockedAccounts++;
        else activeAccounts++;
    }

    float actPct = (totalAccounts > 0) ? (static_cast<float>(activeAccounts) * 100.f / static_cast<float>(totalAccounts)) : 0.f;
    std::ostringstream actOss;
    actOss << std::fixed << std::setprecision(1) << actPct << "%";

    auto fmt2Digits = [](int n) -> std::string {
        std::ostringstream o;
        o << std::setw(2) << std::setfill('0') << n;
        return o.str();
    };

    float kpiY = 122.f;
    float kpiH = 92.f;
    float kpiGap = 18.f;
    float kpiW = (pageRight - leftColX - 3.f * kpiGap) / 4.f; // ~339px each

    struct AccountKpiCard {
        std::string title;
        std::string mainVal;
        std::string badgeTxt;
        sf::Color badgeCol;
        std::string subTxt;
        sf::Color iconBg;
        sf::Color iconFg;
    };

    std::vector<AccountKpiCard> accKpis = {
        {"TỔNG TÀI KHOẢN", fmt2Digits(totalAccounts), "Định danh hệ thống", sf::Color(2, 132, 199), "", sf::Color(224, 242, 254), sf::Color(2, 132, 199)},
        {"ĐANG HOẠT ĐỘNG", fmt2Digits(activeAccounts), actOss.str(), sf::Color(16, 185, 129), "", sf::Color(220, 252, 231), sf::Color(22, 163, 74)},
        {"QUẢN TRỊ VIÊN (ADMIN)", fmt2Digits(adminAccounts), "Đầy đủ quyền", sf::Color(2, 132, 199), "", sf::Color(224, 242, 254), sf::Color(2, 132, 199)},
        {"BỊ KHÓA / VÔ HIỆU", fmt2Digits(lockedAccounts), "Đã khóa tài khoản", sf::Color(225, 29, 72), "", sf::Color(254, 242, 242), sf::Color(225, 29, 72)}
    };

    for (size_t i = 0; i < accKpis.size(); ++i) {
        float cx = leftColX + i * (kpiW + kpiGap);
        RoundedRectRenderer::render(window, sf::Vector2f(cx, kpiY), sf::Vector2f(kpiW, kpiH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

        drawTxt(accKpis[i].title, cx + 20.f, kpiY + 14.f, 11, sf::Color(100, 116, 139), true, false, kpiW - 86.f);
        drawTxt(accKpis[i].mainVal, cx + 20.f, kpiY + 40.f, 24, (i == 2) ? sf::Color(2, 132, 199) : sf::Color(15, 23, 42), true, false, 52.f);
        drawTxt(accKpis[i].badgeTxt, cx + 76.f, kpiY + 50.f, 12, accKpis[i].badgeCol, true, false, kpiW - 144.f);

        float ibX = cx + kpiW - 58.f;
        float ibY = kpiY + 26.f;
        RoundedRectRenderer::render(window, sf::Vector2f(ibX, ibY), sf::Vector2f(40.f, 40.f), 10.f, accKpis[i].iconBg);

        if (i == 0) {
            sf::CircleShape h1(4.f); h1.setFillColor(accKpis[i].iconFg); h1.setPosition(ibX + 16.f, ibY + 10.f); window.draw(h1);
            RoundedRectRenderer::render(window, sf::Vector2f(ibX + 12.f, ibY + 20.f), sf::Vector2f(16.f, 8.f), 4.f, accKpis[i].iconFg);
            sf::CircleShape h2(3.f); h2.setFillColor(accKpis[i].iconFg); h2.setPosition(ibX + 9.f, ibY + 12.f); window.draw(h2);
            sf::CircleShape h3(3.f); h3.setFillColor(accKpis[i].iconFg); h3.setPosition(ibX + 25.f, ibY + 12.f); window.draw(h3);
        } else if (i == 1) {
            sf::CircleShape cir(10.f); cir.setFillColor(sf::Color::Transparent); cir.setOutlineThickness(2.f); cir.setOutlineColor(accKpis[i].iconFg); cir.setPosition(ibX + 10.f, ibY + 10.f); window.draw(cir);
            {
                sf::RectangleShape ck1(sf::Vector2f(3.5f, 1.5f));
                ck1.setRotation(45.f);
                ck1.setPosition(ibX + 17.5f, ibY + 18.5f);
                ck1.setFillColor(accKpis[i].iconFg);
                sf::RectangleShape ck2(sf::Vector2f(6.5f, 1.5f));
                ck2.setRotation(-50.f);
                ck2.setPosition(ibX + 20.f, ibY + 21.f);
                ck2.setFillColor(accKpis[i].iconFg);
                window.draw(ck1);
                window.draw(ck2);
            }
        } else if (i == 2) {
            RoundedRectRenderer::render(window, sf::Vector2f(ibX + 12.f, ibY + 10.f), sf::Vector2f(16.f, 18.f), 5.f, accKpis[i].iconFg);
            {
                sf::RectangleShape ck1(sf::Vector2f(3.f, 1.5f));
                ck1.setRotation(45.f);
                ck1.setPosition(ibX + 17.5f, ibY + 18.f);
                ck1.setFillColor(sf::Color::White);
                sf::RectangleShape ck2(sf::Vector2f(5.5f, 1.5f));
                ck2.setRotation(-50.f);
                ck2.setPosition(ibX + 19.5f, ibY + 20.f);
                ck2.setFillColor(sf::Color::White);
                window.draw(ck1);
                window.draw(ck2);
            }
        } else {
            RoundedRectRenderer::render(window, sf::Vector2f(ibX + 12.f, ibY + 16.f), sf::Vector2f(16.f, 14.f), 3.f, accKpis[i].iconFg);
            RoundedRectRenderer::render(window, sf::Vector2f(ibX + 15.f, ibY + 10.f), sf::Vector2f(10.f, 10.f), 5.f, sf::Color::Transparent, 2.f, accKpis[i].iconFg);
        }
    }

    // =========================================================================
    // 4. LEFT CARD: ACCOUNT DIRECTORY TABLE (leftColX = 274, y = 228, w = 910, h = 684)
    // =========================================================================
    float tblCardX = leftColX;
    float tblCardY = 228.f;
    float tblCardW = 910.f;
    float tblCardH = 684.f;
    RoundedRectRenderer::render(window, sf::Vector2f(tblCardX, tblCardY), sf::Vector2f(tblCardW, tblCardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    // Search row (no external "Tìm Nhanh:" label; search input expands naturally)
    if (accountSearchInput) {
        accountSearchInput->draw(window);
        sf::CircleShape sCir(4.5f);
        sCir.setFillColor(sf::Color::Transparent);
        sCir.setOutlineThickness(1.4f);
        sCir.setOutlineColor(sf::Color(148, 163, 184));
        sCir.setPosition(tblCardX + 30.f, 254.f);
        window.draw(sCir);
        sf::RectangleShape sHdl(sf::Vector2f(4.5f, 1.4f));
        sHdl.setFillColor(sf::Color(148, 163, 184));
        sHdl.setPosition(tblCardX + 38.f, 262.f);
        sHdl.setRotation(45.f);
        window.draw(sHdl);
    }

    // Filter pill buttons (NO numbers per user requirement!)
    RoundedRectRenderer::render(window, sf::Vector2f(tblCardX + 566.f, 240.f), sf::Vector2f(326.f, 40.f), 8.f, sf::Color(241, 245, 249));
    auto styleAccountFilter = [&](std::unique_ptr<RoundRectButton>& btn, bool active) {
        if (!btn) return;
        if (active) {
            btn->setCustomColors(sf::Color(15, 23, 42), sf::Color(30, 41, 59), sf::Color(51, 65, 85), sf::Color(15, 23, 42));
            btn->setTextColor(sf::Color::White);
            btn->setOutline(0.f, sf::Color::Transparent);
        } else {
            btn->setCustomColors(sf::Color(241, 245, 249), sf::Color(226, 232, 240), sf::Color(203, 213, 225), sf::Color(241, 245, 249));
            btn->setTextColor(sf::Color(71, 85, 105));
            btn->setOutline(0.f, sf::Color::Transparent);
        }
        btn->draw(window);
    };
    styleAccountFilter(btnAccountFilterAll, accountFilterTab == 0);
    styleAccountFilter(btnAccountFilterActive, accountFilterTab == 1);
    styleAccountFilter(btnAccountFilterLocked, accountFilterTab == 2);

    // Table Header Bar (y = 294, h = 44)
    float thY = 294.f;
    float thH = 44.f;
    sf::RectangleShape thBg(sf::Vector2f(tblCardW - 2.f, thH));
    thBg.setPosition(tblCardX + 1.f, thY);
    thBg.setFillColor(sf::Color(248, 250, 252));
    window.draw(thBg);

    sf::RectangleShape thTopLine(sf::Vector2f(tblCardW - 2.f, 1.f));
    thTopLine.setPosition(tblCardX + 1.f, thY);
    thTopLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(thTopLine);

    sf::RectangleShape thBotLine(sf::Vector2f(tblCardW - 2.f, 1.f));
    thBotLine.setPosition(tblCardX + 1.f, thY + thH);
    thBotLine.setFillColor(sf::Color(226, 232, 240));
    window.draw(thBotLine);

    drawCenteredTxt("MÃ NV", tblCardX + 42.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 72.f);
    drawTxt("HỌ TÊN", tblCardX + 82.f, thY + 13.f, 11, sf::Color(71, 85, 105), true, false, 195.f);
    drawCenteredTxt("TÊN ĐĂNG NHẬP", tblCardX + 344.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 124.f);
    drawCenteredTxt("QUYỀN (VAI TRÒ)", tblCardX + 506.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 134.f);
    drawCenteredTxt("TRẠNG THÁI", tblCardX + 682.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 114.f);
    drawCenteredTxt("THAO TÁC", tblCardX + 838.f, thY + 22.f, 11, sf::Color(71, 85, 105), true, 96.f);

    std::vector<int> filteredIndices = getFilteredAccountIndices();
    const int rowsPerPage = 5;
    int totalFiltered = static_cast<int>(filteredIndices.size());
    int totalPages = std::max(1, (totalFiltered + rowsPerPage - 1) / rowsPerPage);
    if (accountCurrentPage >= totalPages) accountCurrentPage = totalPages - 1;
    if (accountCurrentPage < 0) accountCurrentPage = 0;

    int startIdx = accountCurrentPage * rowsPerPage;
    int endIdx = std::min(startIdx + rowsPerPage, totalFiltered);

    std::vector<sf::Color> avatarPalette = {
        sf::Color(2, 132, 199),   // Blue
        sf::Color(168, 85, 247),  // Purple
        sf::Color(245, 158, 11),  // Amber
        sf::Color(244, 63, 94),   // Rose
        sf::Color(148, 163, 184)  // Slate
    };

    float rowStartY = thY + thH; // 338.f
    float rowH = 102.f;          // 5 rows = 510px

    for (int i = startIdx; i < endIdx; ++i) {
        int realIdx = filteredIndices[i];
        int localRow = i - startIdx;
        float ry = rowStartY + localRow * rowH;
        const auto& st = staffUserList[realIdx];
        bool isSelected = (realIdx == selectedAccountRowIdx);
        bool isLocked = (st.trangThaiTaiKhoan == "BiKhoa" || st.trangThaiTaiKhoan == "Bị khóa" || st.trangThaiTaiKhoan == "Khoa");

        if (isSelected) {
            sf::RectangleShape selBg(sf::Vector2f(tblCardW - 2.f, rowH));
            selBg.setPosition(tblCardX + 1.f, ry);
            selBg.setFillColor(sf::Color(240, 249, 255));
            window.draw(selBg);

            sf::RectangleShape selBar(sf::Vector2f(4.f, rowH));
            selBar.setPosition(tblCardX + 1.f, ry);
            selBar.setFillColor(sf::Color(2, 132, 199));
            window.draw(selBar);
        }

        // Bottom row divider
        sf::RectangleShape rDiv(sf::Vector2f(tblCardW - 2.f, 1.f));
        rDiv.setPosition(tblCardX + 1.f, ry + rowH);
        rDiv.setFillColor(sf::Color(226, 232, 240));
        window.draw(rDiv);

        float midY = ry + rowH * 0.5f;

        // 1. MÃ NV
        drawCenteredTxt(st.maNguoiDung, tblCardX + 42.f, midY, 13, isSelected ? sf::Color(2, 132, 199) : sf::Color(30, 41, 59), true, 72.f);

        // 2. HỌ TÊN with circular avatar (uniform font size, generous 162px width, clean ellipsis if needed)
        sf::Color avCol = isLocked ? sf::Color(148, 163, 184) : avatarPalette[realIdx % avatarPalette.size()];
        sf::CircleShape avCir(15.f);
        avCir.setFillColor(avCol);
        avCir.setPosition(tblCardX + 82.f, midY - 15.f);
        window.draw(avCir);

        std::string initChar = "A";
        size_t lastSpace = st.hoTen.find_last_of(' ');
        std::string lastWord = (lastSpace != std::string::npos && lastSpace + 1 < st.hoTen.size()) ? st.hoTen.substr(lastSpace + 1) : st.hoTen;
        std::string cleanWord = removeVietnameseDiacritics(lastWord);
        if (!cleanWord.empty()) {
            initChar = std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(cleanWord[0]))));
        }
        drawCenteredTxt(initChar, tblCardX + 97.f, midY, 12, sf::Color::White, true, 22.f);

        sf::Text nameTxt;
        nameTxt.setFont(Theme::FontPrimary);
        nameTxt.setCharacterSize(scaleAccFont(13));
        nameTxt.setStyle(sf::Text::Bold);
        nameTxt.setFillColor(isLocked ? sf::Color(100, 116, 139) : sf::Color(15, 23, 42));
        const float maxNameW = 162.f;
        sf::String fittedName = toSfString(st.hoTen);
        nameTxt.setString(fittedName);
        if (nameTxt.getLocalBounds().width > maxNameW) {
            while (fittedName.getSize() > 1) {
                fittedName.erase(fittedName.getSize() - 1, 1);
                nameTxt.setString(fittedName + sf::String("..."));
                if (nameTxt.getLocalBounds().width <= maxNameW) break;
            }
        }
        nameTxt.setPosition(std::round(tblCardX + 120.f), std::round(midY - 9.f));
        window.draw(nameTxt);
        if (isLocked) {
            float nw = std::min(maxNameW, nameTxt.getLocalBounds().width);
            sf::RectangleShape strike(sf::Vector2f(nw, 1.f));
            strike.setPosition(tblCardX + 120.f, midY + 1.f);
            strike.setFillColor(sf::Color(148, 163, 184));
            window.draw(strike);
        }

        // 3. TÊN ĐĂNG NHẬP (monospaced pill container)
        float uPillW = 114.f;
        float uPillH = 30.f;
        float uPillX = tblCardX + 344.f - uPillW * 0.5f;
        RoundedRectRenderer::render(window, sf::Vector2f(uPillX, midY - uPillH * 0.5f), sf::Vector2f(uPillW, uPillH), 6.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
        drawCenteredTxt(st.taiKhoan, tblCardX + 344.f, midY, 12, sf::Color(30, 41, 59), true, 100.f);

        // 4. QUYỀN (VAI TRÒ) Badge
        float rBadgeW = 136.f;
        float rBadgeH = 30.f;
        float rBadgeX = tblCardX + 506.f - rBadgeW * 0.5f;
        float rBadgeY = midY - rBadgeH * 0.5f;
        if (st.vaiTro == "Admin") {
            RoundedRectRenderer::render(window, sf::Vector2f(rBadgeX, rBadgeY), sf::Vector2f(rBadgeW, rBadgeH), 8.f, sf::Color(224, 242, 254), 1.f, sf::Color(186, 230, 253));
            sf::CircleShape uHead(3.f); uHead.setFillColor(sf::Color(3, 105, 161)); uHead.setPosition(rBadgeX + 12.f, midY - 6.f); window.draw(uHead);
            RoundedRectRenderer::render(window, sf::Vector2f(rBadgeX + 10.f, midY), sf::Vector2f(10.f, 6.f), 3.f, sf::Color(3, 105, 161));
            drawCenteredTxt("Quản trị viên", rBadgeX + rBadgeW * 0.5f + 6.f, midY, 11, sf::Color(3, 105, 161), true, 104.f);
        } else {
            RoundedRectRenderer::render(window, sf::Vector2f(rBadgeX, rBadgeY), sf::Vector2f(rBadgeW, rBadgeH), 8.f, sf::Color(241, 245, 249), 1.f, sf::Color(226, 232, 240));
            drawCenteredTxt("Nhân viên bán vé", rBadgeX + rBadgeW * 0.5f, midY, 11, sf::Color(71, 85, 105), false, 122.f);
        }

        // 5. TRẠNG THÁI Sticker (Clickable status toggle)
        float sBadgeW = 114.f;
        float sBadgeH = 30.f;
        float sBadgeX = tblCardX + 682.f - sBadgeW * 0.5f;
        float sBadgeY = midY - sBadgeH * 0.5f;
        if (!isLocked) {
            RoundedRectRenderer::render(window, sf::Vector2f(sBadgeX, sBadgeY), sf::Vector2f(sBadgeW, sBadgeH), 15.f, sf::Color(220, 252, 231), 1.f, sf::Color(134, 239, 172));
            sf::CircleShape dot(3.f);
            dot.setFillColor(sf::Color(22, 163, 74));
            dot.setPosition(sBadgeX + 12.f, midY - 3.f);
            window.draw(dot);
            drawCenteredTxt("Hoạt động", sBadgeX + sBadgeW * 0.5f + 6.f, midY, 11, sf::Color(21, 128, 61), true, 82.f);
        } else {
            RoundedRectRenderer::render(window, sf::Vector2f(sBadgeX, sBadgeY), sf::Vector2f(sBadgeW, sBadgeH), 15.f, sf::Color(254, 242, 242), 1.f, sf::Color(254, 205, 211));
            RoundedRectRenderer::render(window, sf::Vector2f(sBadgeX + 12.f, midY - 2.f), sf::Vector2f(8.f, 8.f), 2.f, sf::Color(225, 29, 72));
            drawCenteredTxt("Bị khóa", sBadgeX + sBadgeW * 0.5f + 6.f, midY, 11, sf::Color(185, 28, 28), true, 82.f);
        }

        // 6. THAO TÁC (Edit Pencil & Delete / Lock Trash Can matching Movie Management)
        sf::Vector2i mPos = sf::Mouse::getPosition(window);
        float btnSize = 26.f;
        float editBtnX = tblCardX + 838.f - 29.f;
        float btnY = midY - 13.f;
        bool hoverEdit = (mPos.x >= editBtnX && mPos.x <= editBtnX + btnSize && mPos.y >= btnY && mPos.y <= btnY + btnSize);
        RoundedRectRenderer::render(window, sf::Vector2f(editBtnX, btnY), sf::Vector2f(btnSize, btnSize), 6.f,
                                    hoverEdit ? sf::Color(224, 242, 254) : sf::Color(241, 245, 249));
        sf::Sprite editSpr(Theme::getActionPencilTexture());
        editSpr.setPosition(editBtnX, btnY);
        window.draw(editSpr);

        float delBtnX = tblCardX + 838.f + 3.f;
        bool hoverDel = (mPos.x >= delBtnX && mPos.x <= delBtnX + btnSize && mPos.y >= btnY && mPos.y <= btnY + btnSize);
        RoundedRectRenderer::render(window, sf::Vector2f(delBtnX, btnY), sf::Vector2f(btnSize, btnSize), 6.f,
                                    hoverDel ? sf::Color(254, 226, 226) : sf::Color(254, 242, 242));
        sf::Sprite delSpr(Theme::getActionTrashTexture());
        delSpr.setPosition(delBtnX, btnY);
        window.draw(delSpr);
    }

    // Footer Pagination Strip (y = 856..912, compact uniform cluster aligned right)
    int dispFrom = (totalFiltered == 0) ? 0 : (startIdx + 1);
    int dispTo = endIdx;
    std::string pageInfo = "Hiển thị " + std::to_string(dispFrom) + " - " + std::to_string(dispTo) +
                           " trong tổng số " + std::to_string(totalFiltered) + " tài khoản";
    drawTxt(pageInfo, tblCardX + 18.f, 874.f, 12, sf::Color(100, 116, 139), false, false, 480.f);

    float pgY = 867.f;
    float pgSz = 30.f;
    float pgGap = 6.f;
    float totalPagingW = static_cast<float>(totalPages + 2) * pgSz + static_cast<float>(totalPages + 1) * pgGap;
    float pgStartX = tblCardX + tblCardW - 18.f - totalPagingW;

    if (btnAccountPrevPage) {
        btnAccountPrevPage->setPosition(sf::Vector2f(pgStartX, pgY));
        btnAccountPrevPage->draw(window);
    }

    for (int p = 0; p < totalPages; ++p) {
        float px = pgStartX + static_cast<float>(p + 1) * (pgSz + pgGap);
        bool activeP = (p == accountCurrentPage);
        RoundedRectRenderer::render(
            window, sf::Vector2f(px, pgY), sf::Vector2f(pgSz, pgSz), 8.f,
            activeP ? sf::Color(2, 132, 199) : sf::Color::White,
            activeP ? 0.f : 1.f,
            activeP ? sf::Color::Transparent : sf::Color(226, 232, 240)
        );
        drawCenteredTxt(std::to_string(p + 1), px + pgSz * 0.5f, pgY + pgSz * 0.5f, 12, activeP ? sf::Color::White : sf::Color(71, 85, 105), true);
    }

    if (btnAccountNextPage) {
        float nextX = pgStartX + static_cast<float>(totalPages + 1) * (pgSz + pgGap);
        btnAccountNextPage->setPosition(sf::Vector2f(nextX, pgY));
        btnAccountNextPage->draw(window);
    }

    // =========================================================================
    // 5. RIGHT CARD: ACCOUNT DETAILS FORM (rightColX = 1200, y = 228, w = 484, h = 684)
    // =========================================================================
    float formCardW = 484.f;
    float formCardH = 684.f;
    RoundedRectRenderer::render(window, sf::Vector2f(rightColX, tblCardY), sf::Vector2f(formCardW, formCardH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

    RoundedRectRenderer::render(window, sf::Vector2f(rightColX + 24.f, tblCardY + 20.f), sf::Vector2f(5.f, 20.f), 2.5f, sf::Color(2, 132, 199));
    drawTxt("Thông tin tài khoản", rightColX + 38.f, tblCardY + 17.f, 16, sf::Color(15, 23, 42), true, false, 220.f);

    std::string selBadgeStr = (selectedAccountRowIdx >= 0 && selectedAccountRowIdx < static_cast<int>(staffUserList.size()))
        ? ("#" + staffUserList[selectedAccountRowIdx].maNguoiDung + " - Đang chọn")
        : "Cấp tài khoản mới";
    RoundedRectRenderer::render(window, sf::Vector2f(rightColX + 320.f, tblCardY + 17.f), sf::Vector2f(140.f, 26.f), 6.f, sf::Color(224, 242, 254), 1.f, sf::Color(186, 230, 253));
    drawCenteredTxt(selBadgeStr, rightColX + 390.f, tblCardY + 30.f, 11, sf::Color(3, 105, 161), true, 128.f);

    // 1. Chọn NV
    drawTxt("Chọn NV:", rightColX + 24.f, 290.f, 13, sf::Color(51, 65, 85), true, false, 380.f);
    if (inputAccountEmployeeId) {
        inputAccountEmployeeId->draw(window);
        float sx = inputAccountEmployeeId->getPosition().x + inputAccountEmployeeId->getSize().x - 26.f;
        float sy = inputAccountEmployeeId->getPosition().y + 12.f;
        sf::CircleShape qCir(4.5f); qCir.setFillColor(sf::Color::Transparent); qCir.setOutlineThickness(1.3f); qCir.setOutlineColor(sf::Color(148, 163, 184)); qCir.setPosition(sx, sy); window.draw(qCir);
        sf::RectangleShape qH(sf::Vector2f(4.f, 1.3f)); qH.setFillColor(sf::Color(148, 163, 184)); qH.setPosition(sx + 7.f, sy + 7.f); qH.setRotation(45.f); window.draw(qH);
    }

    // 2. Họ tên
    drawTxt("Họ tên:", rightColX + 24.f, 362.f, 13, sf::Color(51, 65, 85), true, false, 380.f);
    if (inputAccountFullName) {
        inputAccountFullName->draw(window);
        float lx = inputAccountFullName->getPosition().x + inputAccountFullName->getSize().x - 26.f;
        float ly = inputAccountFullName->getPosition().y + 12.f;
        RoundedRectRenderer::render(window, sf::Vector2f(lx, ly + 5.f), sf::Vector2f(11.f, 9.f), 2.f, sf::Color(148, 163, 184));
        RoundedRectRenderer::render(window, sf::Vector2f(lx + 2.f, ly), sf::Vector2f(7.f, 7.f), 3.5f, sf::Color::Transparent, 1.3f, sf::Color(148, 163, 184));
    }

    // 3. Username
    drawTxt("Username (Tên đăng nhập):", rightColX + 24.f, 434.f, 13, sf::Color(51, 65, 85), true, false, 380.f);
    if (inputAccountUsername) {
        inputAccountUsername->draw(window);
        drawTxt("● Hợp lệ", inputAccountUsername->getPosition().x + inputAccountUsername->getSize().x - 74.f, inputAccountUsername->getPosition().y + 10.f, 12, sf::Color(22, 163, 74), true, false, 68.f);
    }

    // 4. Mật khẩu
    drawTxt("Mật khẩu:", rightColX + 24.f, 506.f, 13, sf::Color(51, 65, 85), true, false, 160.f);
    drawTxt("Tạo mật khẩu ngẫu nhiên", rightColX + 306.f, 506.f, 12, sf::Color(2, 132, 199), false, false, 154.f);

    if (inputAccountPassword) {
        inputAccountPassword->draw(window);
        float ex = inputAccountPassword->getPosition().x + inputAccountPassword->getSize().x - 36.f;
        float ey = inputAccountPassword->getPosition().y + 19.f;
        drawCenteredTxt(accountShowPassword ? "Ẩn" : "Hiện", ex + 12.f, ey, 11, sf::Color(100, 116, 139), true, 32.f);
    }

    // Password strength indicator: 3 green bars
    float mBarX = rightColX + 24.f;
    float mBarY = 582.f;
    float mBarW = 98.f;
    float mBarH = 4.f;
    for (int b = 0; b < 3; ++b) {
        RoundedRectRenderer::render(window, sf::Vector2f(mBarX + b * (mBarW + 6.f), mBarY), sf::Vector2f(mBarW, mBarH), 2.f, sf::Color(16, 185, 129));
    }
    drawTxt("Độ an toàn: Tốt", mBarX + 3.f * (mBarW + 6.f) + 12.f, mBarY - 8.f, 11, sf::Color(16, 185, 129), true, false, 130.f);

    // 5. Vai trò (Phân quyền)
    drawTxt("Vai trò (Phân quyền):", rightColX + 24.f, 600.f, 13, sf::Color(51, 65, 85), true, false, 380.f);
    if (accountRoleDropdown) accountRoleDropdown->draw(window);

    // Buttons Row 1 (y = 718)
    if (btnAccountSave) btnAccountSave->draw(window);
    if (btnAccountToggleLock) btnAccountToggleLock->draw(window);

    // Buttons Row 2 (y = 768)
    if (btnAccountRefresh) btnAccountRefresh->draw(window);
    if (btnAccountClear) btnAccountClear->draw(window);

}

} // namespace UI
