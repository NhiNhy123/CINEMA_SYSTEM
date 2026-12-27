#include "../../include/UI/CinemaUIApp.h"
#include "../../include/ActivityLog.h"
#include "../../include/ShilftManagement.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <set>
#include <limits>
#include <sqlite3.h>

namespace UI {

static std::string formatDotNumber(long long val) {
    bool neg = false;
    unsigned long long absVal = 0;
    if (val < 0) {
        neg = true;
        absVal = static_cast<unsigned long long>(-(val + 1)) + 1ULL;
    } else {
        absVal = static_cast<unsigned long long>(val);
    }
    std::string s = std::to_string(absVal);
    int n = static_cast<int>(s.length()) - 3;
    while (n > 0) {
        s.insert(n, ".");
        n -= 3;
    }
    return (neg ? "-" : "") + s;
}

static std::string formatVnd(long long val) {
    return formatDotNumber(val) + " VNĐ";
}

static std::string formatDongShort(long long val) {
    return formatDotNumber(val) + " đ";
}

static std::string formatSignedDong(long long val) {
    if (val > 0) return "+" + formatDotNumber(val) + " đ";
    if (val < 0) return formatDotNumber(val) + " đ";
    return "0 đ";
}

static std::string getTodayDateStr() {
    std::time_t t = std::time(nullptr);
    std::tm tmNow{};
#ifdef _WIN32
    localtime_s(&tmNow, &t);
#else
    localtime_r(&t, &tmNow);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%d/%m/%Y", &tmNow);
    return std::string(buf);
}

static std::string getCurrentTimeStr() {
    std::time_t t = std::time(nullptr);
    std::tm tmNow{};
#ifdef _WIN32
    localtime_s(&tmNow, &t);
#else
    localtime_r(&t, &tmNow);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%H:%M:%S", &tmNow);
    return std::string(buf);
}

static std::string getCurrentDateTimeStr() {
    return getTodayDateStr() + " " + getCurrentTimeStr();
}

static bool parseCashInputStrict(const std::string& raw, long long& outValue, std::string& outError) {
    std::string trimmed;
    for (char ch : raw) {
        if (ch != ' ' && ch != '\t' && ch != '.' && ch != ',') {
            trimmed.push_back(ch);
        }
    }
    if (trimmed.empty()) {
        outError = "Vui lòng nhập số tiền mặt thực tế kiểm đếm.";
        return false;
    }
    if (trimmed[0] == '-') {
        outError = "Số tiền mặt thực tế không được âm.";
        return false;
    }
    for (char ch : trimmed) {
        if (ch < '0' || ch > '9') {
            outError = "Số tiền chỉ được chứa chữ số (0-9).";
            return false;
        }
    }
    try {
        long long parsed = std::stoll(trimmed);
        if (parsed < 0 || parsed > 100000000000LL) {
            outError = "Số tiền nhập vào vượt quá giới hạn hợp lệ.";
            return false;
        }
        outValue = parsed;
        return true;
    } catch (...) {
        outError = "Số tiền nhập vào không hợp lệ.";
        return false;
    }
}

struct ShiftRecord {
    std::string maCa;
    std::string maNV;
    std::string tenNV;
    std::string ngayLam;
    std::string gioBatDau;
    std::string gioKetThuc;
    long long doanhThu = 0;
    long long tienThucTe = 0;
    long long chenhLech = 0;
    std::string trangThai;
    bool daKhoa = false;
};

struct AdminShiftMovieStat {
    std::string title;
    std::string detail;
    long long revenueVal = 0;
    std::string revenue;
    std::string share;
    bool highlightShare = false;
};

struct AdminTopFnbStat {
    int qtyVal = 0;
    long long revVal = 0;
    std::string qty;
    std::string name;
};

struct AdminVoucherStat {
    std::string maKhuyenMai;
    std::string maCode;
    std::string tenKhuyenMai;
    long long tienGiam = 0;
    int soLuot = 0;
};

struct AdminShiftProfile {
    std::string maCa;
    std::string tenCa;
    std::string quay;
    std::string thuNgan;
    std::string maNV;
    std::string khungGio;
    std::string gioBatDau;
    std::string gioKetThuc;
    std::string ngay;
    long long tongDoanhThu = 0;
    long long tienThucTe = 0;
    long long chenhLech = 0;
    std::string trangThai;
    bool daKhoa = false;
    std::string nguoiDuyet;
    std::string thoiGianDuyet;
    int tongLuotGD = 0;
    long long doanhThuVe = 0;
    int tongSoVe = 0;
    int veVip = 0;
    int veThuong = 0;
    int veSweetbox = 0;
    long long doanhThuFnb = 0;
    int soComboMonLe = 0;
    long long voucherGiamGia = 0;
    int soLuotVoucher = 0;
    bool voucherDataVerified = false;
    long long tienGocTong = 0;
    int soDiemQuyDoiTong = 0;
    long long tienGiamDiemTong = 0;
    long long doanhThuNguon = 0;
    bool coDuLieuNguon = false;
    long long tienMatHT = 0;
    long long tienMatThucTe = 0;
    long long quetQrHT = 0;
    long long quetQrThucTe = 0;
    int soGdQR = 0;
    long long caThePosHT = 0;
    long long caThePosThucTe = 0;
    int soGdCard = 0;
    std::vector<AdminShiftMovieStat> mvStats;
    std::vector<AdminTopFnbStat> topFnbs;
    std::vector<AdminVoucherStat> vouchers;
};

static int parseTimeSeconds(const std::string& tStr, int defaultSec = 0) {
    if (tStr.empty()) return defaultSec;
    int h = 0, m = 0, s = 0;
    int n = std::sscanf(tStr.c_str(), "%d:%d:%d", &h, &m, &s);
    if (n >= 2) {
        return h * 3600 + m * 60 + (n >= 3 ? s : 0);
    }
    if (n == 1) {
        return h * 3600;
    }
    return defaultSec;
}

static bool staffIdMatches(const std::string& a, const std::string& b) {
    if (a == b) return true;
    if ((a == "U002" && b == "U02") || (a == "U02" && b == "U002")) return true;
    if ((a == "U001" && b == "U01") || (a == "U01" && b == "U001")) return true;
    return false;
}

static std::string inferShiftNameFromStart(const std::string& gioBD) {
    int sec = parseTimeSeconds(gioBD, 8 * 3600);
    int h = sec / 3600;
    if (h < 12) return "Ca Sáng";
    if (h < 18) return "Ca Chiều";
    return "Ca Tối";
}

static std::string formatShiftTimeShort(const std::string& gioBD, const std::string& gioKT) {
    std::string b = gioBD.size() >= 5 ? gioBD.substr(0, 5) : gioBD;
    std::string e = (gioKT == "Đang trực" || gioKT.empty()) ? "Đang trực" : (gioKT.size() >= 5 ? gioKT.substr(0, 5) : gioKT);
    if (b.empty()) b = "--:--";
    return b + " - " + e;
}

static std::string getShiftStatusLabel(const std::string& trangThai) {
    if (trangThai == "DaDuyet") return "Đã duyệt";
    if (trangThai == "YeuCauDieuChinh") return "Từ chối";
    if (trangThai == "DangLam") return "Đang trực";
    return "Chờ duyệt";
}

static void getShiftStatusColors(const std::string& trangThai, sf::Color& bg, sf::Color& border, sf::Color& fg, sf::Color& dot) {
    if (trangThai == "DaDuyet") {
        bg = sf::Color(220, 252, 231);
        border = sf::Color(134, 239, 172);
        fg = sf::Color(21, 128, 61);
        dot = sf::Color(22, 163, 74);
    } else if (trangThai == "YeuCauDieuChinh") {
        bg = sf::Color(254, 226, 226);
        border = sf::Color(252, 165, 165);
        fg = sf::Color(185, 28, 28);
        dot = sf::Color(220, 38, 38);
    } else if (trangThai == "DangLam") {
        bg = sf::Color(224, 242, 254);
        border = sf::Color(125, 211, 252);
        fg = sf::Color(3, 105, 161);
        dot = sf::Color(2, 132, 199);
    } else {
        bg = sf::Color(254, 243, 199);
        border = sf::Color(252, 211, 77);
        fg = sf::Color(180, 83, 9);
        dot = sf::Color(217, 119, 6);
    }
}

static std::vector<AdminShiftProfile> s_cachedAdminProfiles;
static std::vector<ShiftRecord> s_cachedHistoryRecords;
static std::vector<ShiftRecord> s_cachedStaffHistoryRecords;

static bool compareShiftRecordDesc(const ShiftRecord& a, const ShiftRecord& b) {
    int ka = DateFormat::dateKey(a.ngayLam);
    int kb = DateFormat::dateKey(b.ngayLam);
    if (ka != kb) return ka > kb;
    int ta = parseTimeSeconds(a.gioBatDau, 0);
    int tb = parseTimeSeconds(b.gioBatDau, 0);
    if (ta != tb) return ta > tb;
    return a.maCa > b.maCa;
}

static std::vector<ShiftRecord> loadStaffShiftHistoryFromDB(const std::string& staffId, std::string& outError) {
    outError.clear();
    std::vector<ShiftRecord> rows;
    if (staffId.empty()) return rows;

    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) != SQLITE_OK || !dbConn) {
        outError = "Không thể mở cơ sở dữ liệu DATA/cinema.db.";
        if (dbConn) sqlite3_close(dbConn);
        return rows;
    }

    sqlite3_exec(dbConn, "CREATE INDEX IF NOT EXISTS idx_shift_managements_staff_status ON shift_managements(maNhanVien, trangThai);", nullptr, nullptr, nullptr);

    std::string staffFullName;
    {
        sqlite3_stmt* uStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, "SELECT hoTen FROM users WHERE maNguoiDung = ? LIMIT 1;", -1, &uStmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(uStmt, 1, staffId.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(uStmt) == SQLITE_ROW) {
                const char* nm = reinterpret_cast<const char*>(sqlite3_column_text(uStmt, 0));
                if (nm) staffFullName = nm;
            }
            sqlite3_finalize(uStmt);
        }
    }

    sqlite3_stmt* stmt = nullptr;
    const char* q =
        "SELECT maCa, maNhanVien, tenNhanVien, ngayLam, gioBatDau, gioKetThuc, "
        "doanhThuHeThong, tienThucTe, chenhLech, trangThai, daKhoaBaoCao "
        "FROM shift_managements WHERE maNhanVien = ?;";
    if (sqlite3_prepare_v2(dbConn, q, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, staffId.c_str(), -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            auto colStr = [&](int c) -> std::string {
                const char* pStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, c));
                return pStr ? std::string(pStr) : "";
            };
            ShiftRecord hr;
            hr.maCa = colStr(0);
            hr.maNV = colStr(1);
            hr.tenNV = colStr(2);
            if (hr.tenNV.empty() || hr.tenNV == "Pham Nhu Anh Thu") {
                hr.tenNV = !staffFullName.empty() ? staffFullName : hr.maNV;
            }
            hr.ngayLam = DateFormat::normalizeDate(colStr(3));
            hr.gioBatDau = colStr(4);
            hr.gioKetThuc = colStr(5);
            try { hr.doanhThu = std::stoll(colStr(6)); } catch (...) { hr.doanhThu = 0; }
            try { hr.tienThucTe = std::stoll(colStr(7)); } catch (...) { hr.tienThucTe = 0; }
            hr.chenhLech = hr.tienThucTe - hr.doanhThu;
            hr.trangThai = colStr(9);
            hr.daKhoa = (colStr(10) == "true" || colStr(10) == "1");
            rows.push_back(hr);
        }
        sqlite3_finalize(stmt);
    } else {
        outError = "Lỗi truy vấn lịch sử ca trực của nhân viên.";
    }
    sqlite3_close(dbConn);

    std::sort(rows.begin(), rows.end(), compareShiftRecordDesc);
    return rows;
}

static bool verifyAdminManagerPin(const std::string& pin, std::string& outError) {
    if (pin.empty()) {
        outError = "Vui lòng nhập mã PIN quản lý.";
        return false;
    }
    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) != SQLITE_OK || !dbConn) {
        if (dbConn) sqlite3_close(dbConn);
        outError = "Không thể kết nối CSDL để xác thực mã PIN.";
        return false;
    }

    bool valid = false;
    sqlite3_stmt* stmt = nullptr;
    const char* qPin = "SELECT 1 FROM users WHERE vaiTro='Admin' AND trangThaiLamViec!='DaNghi' AND matKhau=? LIMIT 1;";
    if (sqlite3_prepare_v2(dbConn, qPin, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, pin.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            valid = true;
        }
        sqlite3_finalize(stmt);
    } else {
        outError = "Lỗi truy vấn xác thực mã PIN quản lý.";
    }
    sqlite3_close(dbConn);

    if (!valid && outError.empty()) {
        outError = "Mã PIN quản lý không chính xác.";
    }
    return valid;
}

static std::vector<std::string> loadHandoverStaffOptionsFromDB() {
    std::vector<std::string> opts;
    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
        sqlite3_stmt* stmt = nullptr;
        const char* q =
            "SELECT maNguoiDung, hoTen FROM users "
            "WHERE vaiTro = 'Staff' "
            "  AND COALESCE(trangThaiLamViec, '') != 'DaNghi' "
            "  AND COALESCE(trangThaiTaiKhoan, 'HoatDong') != 'BiKhoa' "
            "ORDER BY maNguoiDung ASC;";
        if (sqlite3_prepare_v2(dbConn, q, -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* cId = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                const char* cName = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                std::string id = cId ? cId : "";
                std::string nm = cName ? cName : "";
                if (!id.empty() && !nm.empty()) {
                    opts.push_back(nm + " (" + id + ")");
                }
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(dbConn);
    }
    return opts;
}

static std::vector<AdminShiftProfile> loadAdminShiftProfilesFromDB(std::string& outError) {
    outError.clear();
    std::vector<AdminShiftProfile> result;
    s_cachedHistoryRecords.clear();

    sqlite3* dbConn = nullptr;
    if (sqlite3_open("DATA/cinema.db", &dbConn) != SQLITE_OK || !dbConn) {
        outError = "Không thể mở cơ sở dữ liệu DATA/cinema.db.";
        if (dbConn) sqlite3_close(dbConn);
        return result;
    }

    // Load staff names map from users
    std::map<std::string, std::string> userNames;
    {
        sqlite3_stmt* uStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, "SELECT maNguoiDung, hoTen FROM users;", -1, &uStmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(uStmt) == SQLITE_ROW) {
                const char* id = reinterpret_cast<const char*>(sqlite3_column_text(uStmt, 0));
                const char* nm = reinterpret_cast<const char*>(sqlite3_column_text(uStmt, 1));
                if (id && nm && nm[0] != '\0') userNames[id] = nm;
            }
            sqlite3_finalize(uStmt);
        }
    }

    // Check optional audit columns on shift_managements
    bool hasAuditCols = false;
    {
        sqlite3_stmt* pStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, "PRAGMA table_info(shift_managements);", -1, &pStmt, nullptr) == SQLITE_OK) {
            bool hasApprover = false, hasTime = false;
            while (sqlite3_step(pStmt) == SQLITE_ROW) {
                const char* colName = reinterpret_cast<const char*>(sqlite3_column_text(pStmt, 1));
                if (colName) {
                    std::string cn(colName);
                    if (cn == "nguoiDuyet") hasApprover = true;
                    if (cn == "thoiGianDuyet") hasTime = true;
                }
            }
            hasAuditCols = hasApprover && hasTime;
            sqlite3_finalize(pStmt);
        }
    }

    struct RawShiftRow {
        std::string maCa, maNV, tenNV, ngayLam, gioBD, gioKT, trangThai, nguoiDuyet, thoiGianDuyet;
        long long doanhThu = 0, tienThucTe = 0, chenhLech = 0;
        bool daKhoa = false;
    };
    std::vector<RawShiftRow> shiftRows;
    {
        sqlite3_stmt* stmt = nullptr;
        const char* q = hasAuditCols
            ? "SELECT maCa, maNhanVien, tenNhanVien, ngayLam, gioBatDau, gioKetThuc, doanhThuHeThong, tienThucTe, chenhLech, trangThai, daKhoaBaoCao, COALESCE(nguoiDuyet,''), COALESCE(thoiGianDuyet,'') FROM shift_managements ORDER BY maCa DESC;"
            : "SELECT maCa, maNhanVien, tenNhanVien, ngayLam, gioBatDau, gioKetThuc, doanhThuHeThong, tienThucTe, chenhLech, trangThai, daKhoaBaoCao FROM shift_managements ORDER BY maCa DESC;";
        if (sqlite3_prepare_v2(dbConn, q, -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                auto colStr = [&](int c) -> std::string {
                    const char* pStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, c));
                    return pStr ? std::string(pStr) : "";
                };
                RawShiftRow r;
                r.maCa = colStr(0);
                r.maNV = colStr(1);
                r.tenNV = colStr(2);
                if (r.tenNV == "Pham Nhu Anh Thu" || r.tenNV.empty()) {
                    r.tenNV = userNames.count(r.maNV) ? userNames[r.maNV] : "Phạm Như Anh Thư";
                }
                r.ngayLam = DateFormat::normalizeDate(colStr(3));
                r.gioBD = colStr(4);
                r.gioKT = colStr(5);
                try { r.doanhThu = std::stoll(colStr(6)); } catch (...) { r.doanhThu = 0; }
                try { r.tienThucTe = std::stoll(colStr(7)); } catch (...) { r.tienThucTe = 0; }
                r.chenhLech = r.tienThucTe - r.doanhThu;
                r.trangThai = colStr(9);
                r.daKhoa = (colStr(10) == "true" || colStr(10) == "1");
                if (hasAuditCols) {
                    r.nguoiDuyet = colStr(11);
                    r.thoiGianDuyet = colStr(12);
                }
                shiftRows.push_back(r);

                ShiftRecord hr;
                hr.maCa = r.maCa;
                hr.maNV = r.maNV;
                hr.tenNV = r.tenNV;
                hr.ngayLam = r.ngayLam;
                hr.gioBatDau = r.gioBD;
                hr.gioKetThuc = r.gioKT;
                hr.doanhThu = r.doanhThu;
                hr.tienThucTe = r.tienThucTe;
                hr.chenhLech = r.chenhLech;
                hr.trangThai = r.trangThai;
                hr.daKhoa = r.daKhoa;
                s_cachedHistoryRecords.push_back(hr);
            }
            sqlite3_finalize(stmt);
        } else {
            outError = "Lỗi đọc bảng shift_managements từ cơ sở dữ liệu.";
            sqlite3_close(dbConn);
            return result;
        }
    }

    // Load all valid paid invoices once
    struct RawInv {
        std::string maHD, maNV, dateStr, timeStr, method, maCa;
        std::string maKhuyenMai, tenVoucher;
        long long tongTien = 0;
        long long tienGiamVoucher = 0;
        long long tienGoc = 0;
        int soDiemQuyDoi = 0;
        long long tienGiamDiem = 0;
        int timeSec = 0;
    };
    std::vector<RawInv> allInvs;
    {
        bool hasTenVoucherCol = false;
        bool hasSnapshotCols = false;
        sqlite3_stmt* colStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, "PRAGMA table_info(invoices);", -1, &colStmt, nullptr) == SQLITE_OK) {
            bool hasGoc = false, hasDiem = false, hasGiamDiem = false;
            while (sqlite3_step(colStmt) == SQLITE_ROW) {
                const char* cn = reinterpret_cast<const char*>(sqlite3_column_text(colStmt, 1));
                if (!cn) continue;
                std::string s(cn);
                if (s == "tenVoucher") hasTenVoucherCol = true;
                else if (s == "tienGoc") hasGoc = true;
                else if (s == "soDiemQuyDoi") hasDiem = true;
                else if (s == "tienGiamDiem") hasGiamDiem = true;
            }
            hasSnapshotCols = hasGoc && hasDiem && hasGiamDiem;
            sqlite3_finalize(colStmt);
        }

        bool hasShiftLinksTable = false;
        {
            sqlite3_stmt* tblStmt = nullptr;
            if (sqlite3_prepare_v2(dbConn, "SELECT 1 FROM sqlite_master WHERE type='table' AND name='shift_invoice_links';", -1, &tblStmt, nullptr) == SQLITE_OK) {
                if (sqlite3_step(tblStmt) == SQLITE_ROW) hasShiftLinksTable = true;
                sqlite3_finalize(tblStmt);
            }
        }

        sqlite3_stmt* stmt = nullptr;
        std::string qStr;
        if (hasShiftLinksTable) {
            qStr = "SELECT i.maHoaDon, i.maNhanVien, i.thoiGianLap, i.tongTien, i.hinhThucThanhToan, l.maCa, "
                   "COALESCE(i.maKhuyenMai,''), COALESCE(CAST(i.tienGiamVoucher AS INTEGER),0), ";
            qStr += hasTenVoucherCol ? "COALESCE(i.tenVoucher,''), " : "'', ";
            qStr += hasSnapshotCols
                ? "COALESCE(CAST(i.tienGoc AS INTEGER),0), COALESCE(CAST(i.soDiemQuyDoi AS INTEGER),0), COALESCE(CAST(i.tienGiamDiem AS INTEGER),0) "
                : "0, 0, 0 ";
            qStr += "FROM shift_invoice_links l "
                    "INNER JOIN invoices i ON i.maHoaDon = l.maHoaDon "
                    "WHERE i.trangThaiThanhToan IN ('DaThanhToan', 'DaTra');";
        } else {
            qStr = "SELECT maHoaDon, maNhanVien, thoiGianLap, tongTien, hinhThucThanhToan, maCa, "
                   "COALESCE(maKhuyenMai,''), COALESCE(CAST(tienGiamVoucher AS INTEGER),0), ";
            qStr += hasTenVoucherCol ? "COALESCE(tenVoucher,''), " : "'', ";
            qStr += hasSnapshotCols
                ? "COALESCE(CAST(tienGoc AS INTEGER),0), COALESCE(CAST(soDiemQuyDoi AS INTEGER),0), COALESCE(CAST(tienGiamDiem AS INTEGER),0) "
                : "0, 0, 0 ";
            qStr += "FROM invoices WHERE trangThaiThanhToan IN ('DaThanhToan', 'DaTra');";
        }
        if (sqlite3_prepare_v2(dbConn, qStr.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                auto colStr = [&](int c) -> std::string {
                    const char* pStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, c));
                    return pStr ? std::string(pStr) : "";
                };
                RawInv inv;
                inv.maHD = colStr(0);
                inv.maNV = colStr(1);
                std::string dt = colStr(2);
                size_t sp = dt.find(' ');
                if (sp != std::string::npos) {
                    inv.dateStr = DateFormat::normalizeDate(dt.substr(0, sp));
                    inv.timeStr = dt.substr(sp + 1);
                } else {
                    inv.dateStr = DateFormat::normalizeDate(dt);
                    inv.timeStr = "12:00:00";
                }
                inv.timeSec = parseTimeSeconds(inv.timeStr, 12 * 3600);
                try { inv.tongTien = std::stoll(colStr(3)); } catch (...) { inv.tongTien = 0; }
                inv.method = colStr(4);
                inv.maCa = colStr(5);
                inv.maKhuyenMai = colStr(6);
                try { inv.tienGiamVoucher = std::stoll(colStr(7)); } catch (...) { inv.tienGiamVoucher = 0; }
                inv.tenVoucher = colStr(8);
                inv.tienGoc = sqlite3_column_int64(stmt, 9);
                inv.soDiemQuyDoi = sqlite3_column_int(stmt, 10);
                inv.tienGiamDiem = sqlite3_column_int64(stmt, 11);
                allInvs.push_back(inv);
            }
            sqlite3_finalize(stmt);
        }
    }

    struct PromoRuleInfo {
        std::string tenKhuyenMai;
        std::string maCode;
        double phanTramGiam = 0.0;
        long long mucGiamToiDa = 0;
    };
    std::map<std::string, PromoRuleInfo> promotionInfoById;
    {
        sqlite3_stmt* promoStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn,
            "SELECT maKhuyenMai, COALESCE(tenKhuyenMai,''), COALESCE(maCode,''), "
            "COALESCE(phanTramGiam,0), COALESCE(CAST(mucGiamToiDa AS INTEGER),0) FROM promotions;",
            -1, &promoStmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(promoStmt) == SQLITE_ROW) {
                const char* cId = reinterpret_cast<const char*>(sqlite3_column_text(promoStmt, 0));
                const char* cName = reinterpret_cast<const char*>(sqlite3_column_text(promoStmt, 1));
                const char* cCode = reinterpret_cast<const char*>(sqlite3_column_text(promoStmt, 2));
                std::string id = cId ? cId : "";
                if (!id.empty()) {
                    PromoRuleInfo info;
                    info.tenKhuyenMai = cName ? cName : "";
                    info.maCode = cCode ? cCode : "";
                    info.phanTramGiam = sqlite3_column_double(promoStmt, 3);
                    info.mucGiamToiDa = sqlite3_column_int64(promoStmt, 4);
                    promotionInfoById[id] = info;
                }
            }
            sqlite3_finalize(promoStmt);
        }
    }

    struct VoucherUsageRow {
        std::string maKhuyenMai;
        std::string tenKhuyenMai;
        std::string maCode;
        long long soTienGiam = 0;
    };
    bool hasVoucherUsageTable = false;
    std::map<std::string, std::vector<VoucherUsageRow> > voucherUsageByInvoice;
    {
        sqlite3_stmt* tblStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, "SELECT 1 FROM sqlite_master WHERE type='table' AND name='invoice_voucher_usage';", -1, &tblStmt, nullptr) == SQLITE_OK) {
            if (sqlite3_step(tblStmt) == SQLITE_ROW) hasVoucherUsageTable = true;
            sqlite3_finalize(tblStmt);
        }
        if (hasVoucherUsageTable) {
            sqlite3_stmt* vuStmt = nullptr;
            const char* qVu =
                "SELECT u.maHoaDon, u.maKhuyenMai, CAST(u.soTienGiam AS INTEGER), "
                "COALESCE(p.tenKhuyenMai, ''), COALESCE(p.maCode, '') "
                "FROM invoice_voucher_usage u "
                "INNER JOIN invoices i ON i.maHoaDon = u.maHoaDon "
                "LEFT JOIN promotions p ON p.maKhuyenMai = u.maKhuyenMai "
                "WHERE i.trangThaiThanhToan IN ('DaThanhToan', 'DaTra');";
            if (sqlite3_prepare_v2(dbConn, qVu, -1, &vuStmt, nullptr) == SQLITE_OK) {
                while (sqlite3_step(vuStmt) == SQLITE_ROW) {
                    auto colStr = [&](int c) -> std::string {
                        const char* pStr = reinterpret_cast<const char*>(sqlite3_column_text(vuStmt, c));
                        return pStr ? std::string(pStr) : "";
                    };
                    std::string hdId = colStr(0);
                    VoucherUsageRow row;
                    row.maKhuyenMai = colStr(1);
                    row.soTienGiam = sqlite3_column_int64(vuStmt, 2);
                    row.tenKhuyenMai = colStr(3);
                    row.maCode = colStr(4);
                    if (!hdId.empty() && !row.maKhuyenMai.empty() && row.soTienGiam > 0) {
                        voucherUsageByInvoice[hdId].push_back(row);
                    }
                }
                sqlite3_finalize(vuStmt);
            }
        }
    }

    struct PointRedemptionRow {
        int soDiemDaDung = 0;
        long long soTienGiam = 0;
    };
    bool hasPointRedemptionTable = false;
    std::map<std::string, PointRedemptionRow> pointRedemptionByInvoice;
    {
        sqlite3_stmt* tblStmt = nullptr;
        if (sqlite3_prepare_v2(dbConn, "SELECT 1 FROM sqlite_master WHERE type='table' AND name='invoice_point_redemptions';", -1, &tblStmt, nullptr) == SQLITE_OK) {
            if (sqlite3_step(tblStmt) == SQLITE_ROW) hasPointRedemptionTable = true;
            sqlite3_finalize(tblStmt);
        }
        if (hasPointRedemptionTable) {
            sqlite3_stmt* prStmt = nullptr;
            const char* qPr =
                "SELECT r.maHoaDon, r.soDiemDaDung, CAST(r.soTienGiam AS INTEGER) "
                "FROM invoice_point_redemptions r "
                "INNER JOIN invoices i ON i.maHoaDon = r.maHoaDon "
                "WHERE i.trangThaiThanhToan IN ('DaThanhToan', 'DaTra');";
            if (sqlite3_prepare_v2(dbConn, qPr, -1, &prStmt, nullptr) == SQLITE_OK) {
                while (sqlite3_step(prStmt) == SQLITE_ROW) {
                    const char* cHd = reinterpret_cast<const char*>(sqlite3_column_text(prStmt, 0));
                    std::string hdId = cHd ? cHd : "";
                    if (!hdId.empty()) {
                        PointRedemptionRow r;
                        r.soDiemDaDung = std::max(0, sqlite3_column_int(prStmt, 1));
                        r.soTienGiam = std::max(0LL, sqlite3_column_int64(prStmt, 2));
                        pointRedemptionByInvoice[hdId] = r;
                    }
                }
                sqlite3_finalize(prStmt);
            }
        }
    }

    for (const auto& sr : shiftRows) {
        AdminShiftProfile p;
        p.maCa = sr.maCa;
        p.tenCa = inferShiftNameFromStart(sr.gioBD);
        p.quay = "Quầy 01";
        p.thuNgan = sr.tenNV;
        p.maNV = sr.maNV;
        p.gioBatDau = sr.gioBD;
        p.gioKetThuc = sr.gioKT;
        p.khungGio = formatShiftTimeShort(sr.gioBD, sr.gioKT);
        p.ngay = sr.ngayLam;
        p.tongDoanhThu = sr.doanhThu;
        p.tienThucTe = sr.tienThucTe;
        p.chenhLech = sr.tienThucTe - sr.doanhThu;
        p.trangThai = sr.trangThai;
        p.daKhoa = sr.daKhoa;
        p.nguoiDuyet = sr.nguoiDuyet;
        p.thoiGianDuyet = sr.thoiGianDuyet;

        int startSec = parseTimeSeconds(sr.gioBD, 0);
        int endSec = parseTimeSeconds(sr.gioKT, 24 * 3600 - 1);
        if (endSec < startSec) endSec = 24 * 3600 - 1;

        std::vector<std::string> matchedInvIds;
        std::vector<const RawInv*> matchedInvs;
        long long invCash = 0, invQr = 0, invCard = 0;
        int qrCnt = 0, cardCnt = 0;
        p.voucherGiamGia = 0;
        p.soLuotVoucher = 0;
        p.voucherDataVerified = true;
        std::map<std::string, AdminVoucherStat> voucherAgg;

        for (const auto& inv : allInvs) {
            bool match = (!inv.maCa.empty() && !sr.maCa.empty() && inv.maCa == sr.maCa);
            if (!match) continue;

            matchedInvIds.push_back(inv.maHD);
            matchedInvs.push_back(&inv);
            p.tienGocTong += inv.tienGoc;
            if (hasPointRedemptionTable) {
                auto prIt = pointRedemptionByInvoice.find(inv.maHD);
                if (prIt != pointRedemptionByInvoice.end()) {
                    p.soDiemQuyDoiTong += prIt->second.soDiemDaDung;
                    p.tienGiamDiemTong += prIt->second.soTienGiam;
                }
            } else {
                p.soDiemQuyDoiTong += std::max(0, inv.soDiemQuyDoi);
                p.tienGiamDiemTong += std::max(0LL, inv.tienGiamDiem);
            }
            if (inv.method == "QueQR" || inv.method == "QR_PAY") {
                invQr += inv.tongTien;
                qrCnt++;
            } else if (inv.method == "TheNganHang" || inv.method == "CARD") {
                invCard += inv.tongTien;
                cardCnt++;
            } else {
                invCash += inv.tongTien;
            }
        }

        p.tongLuotGD = static_cast<int>(matchedInvIds.size());

        // Revenue comes only from invoices explicitly linked to this shift.
        p.doanhThuNguon = invCash + invQr + invCard;
        p.coDuLieuNguon = !matchedInvIds.empty();
        if (p.coDuLieuNguon) {
            p.tongDoanhThu = p.doanhThuNguon;
            p.chenhLech = p.tienThucTe - p.tongDoanhThu;
        } else {
            p.tongDoanhThu = 0;
            p.chenhLech = p.tienThucTe;
        }

        p.quetQrHT = invQr;
        p.soGdQR = qrCnt;

        p.caThePosHT = invCard;
        p.soGdCard = cardCnt;

        p.tienMatHT = invCash;

        // CSDL stores only one total actual value, not separate actual QR/card/cash amounts.
        // Do not redistribute or infer a method breakdown that has no source record.
        p.quetQrThucTe = 0;
        p.caThePosThucTe = 0;
        p.tienMatThucTe = 0;

        // Ticket & F&B breakdown per matched invoice (no join multiplication)
        long long rawTicketRev = 0;
        int totalTickets = 0, vipCnt = 0, stdCnt = 0, swCnt = 0;
        std::map<std::string, long long> invTicketRevMap;
        std::map<std::string, long long> invFnbRevMap;

        struct MovieAgg {
            std::string title;
            std::set<std::string> showtimes;
            int total = 0, vip = 0, std = 0, sw = 0;
            long long rev = 0;
        };
        std::map<std::string, MovieAgg> movieAggMap;

        long long rawFnbRev = 0;
        int fnbQtyTotal = 0;
        struct FnbAgg {
            int qty = 0;
            long long rev = 0;
        };
        std::map<std::string, FnbAgg> fnbItemAgg;

        sqlite3_stmt* tkStmt = nullptr;
        const char* qTk =
            "SELECT t.maSuatChieu, t.maGhe, CAST(t.giaVeThucTe AS INTEGER), "
            "COALESCE(m.tenPhim, s.maPhim, 'Phim chiếu rạp'), "
            "COALESCE(st.loaiGhe, ''), COALESCE(CAST(st.donGiaGhe AS INTEGER), 0) "
            "FROM tickets t "
            "LEFT JOIN showtimes s ON t.maSuatChieu = s.maSuatChieu "
            "LEFT JOIN movies m ON s.maPhim = m.maPhim "
            "LEFT JOIN seats st ON st.maPhong = s.maPhong AND st.maGhe = t.maGhe "
            "WHERE t.maHoaDon = ? AND COALESCE(t.trangThaiSuDung, '') != 'DaHuy';";
        bool tkPrepared = (sqlite3_prepare_v2(dbConn, qTk, -1, &tkStmt, nullptr) == SQLITE_OK);

        sqlite3_stmt* fbStmt = nullptr;
        const char* qFb =
            "SELECT COALESCE(NULLIF(tenMatHangTaiThoiDiem, ''), maMatHang), CAST(soLuong AS INTEGER), "
            "CASE WHEN CAST(soLuong AS INTEGER) > 0 AND donGiaTaiThoiDiem > 0 "
            "     THEN CAST(ROUND(CAST(soLuong AS INTEGER) * donGiaTaiThoiDiem) AS INTEGER) "
            "     ELSE CAST(thanhTien AS INTEGER) END "
            "FROM invoice_fb_items WHERE maHoaDon = ?;";
        bool fbPrepared = (sqlite3_prepare_v2(dbConn, qFb, -1, &fbStmt, nullptr) == SQLITE_OK);

        for (const RawInv* invPtr : matchedInvs) {
            const std::string& hdId = invPtr->maHD;

            // 1. Read gross F&B for this invoice (soLuong * donGiaTaiThoiDiem at time of sale)
            long long invGrossFb = 0;
            if (fbPrepared) {
                sqlite3_reset(fbStmt);
                sqlite3_clear_bindings(fbStmt);
                sqlite3_bind_text(fbStmt, 1, hdId.c_str(), -1, SQLITE_TRANSIENT);
                while (sqlite3_step(fbStmt) == SQLITE_ROW) {
                    const char* cName = reinterpret_cast<const char*>(sqlite3_column_text(fbStmt, 0));
                    int qty = sqlite3_column_int(fbStmt, 1);
                    long long tt = sqlite3_column_int64(fbStmt, 2);
                    std::string nm = (cName && cName[0] != '\0') ? cName : "Món F&B";
                    if (qty <= 0) qty = 1;
                    rawFnbRev += tt;
                    invGrossFb += tt;
                    invFnbRevMap[hdId] += tt;
                    fnbQtyTotal += qty;
                    fnbItemAgg[nm].qty += qty;
                    fnbItemAgg[nm].rev += tt;
                }
            }

            // 2. Read tickets for this invoice; detect if older POS prorated voucher/point discount into giaVeThucTe
            struct InvTkRow {
                std::string scStr, gheStr, phimStr, loaiStr;
                long long storedPrice = 0;
                long long seatPrice = 0;
            };
            std::vector<InvTkRow> invTkRows;
            long long sumStoredTk = 0, sumSeatTk = 0;
            if (tkPrepared) {
                sqlite3_reset(tkStmt);
                sqlite3_clear_bindings(tkStmt);
                sqlite3_bind_text(tkStmt, 1, hdId.c_str(), -1, SQLITE_TRANSIENT);
                while (sqlite3_step(tkStmt) == SQLITE_ROW) {
                    const char* cSc = reinterpret_cast<const char*>(sqlite3_column_text(tkStmt, 0));
                    const char* cGhe = reinterpret_cast<const char*>(sqlite3_column_text(tkStmt, 1));
                    long long gGia = sqlite3_column_int64(tkStmt, 2);
                    const char* cPhim = reinterpret_cast<const char*>(sqlite3_column_text(tkStmt, 3));
                    const char* cLoai = reinterpret_cast<const char*>(sqlite3_column_text(tkStmt, 4));
                    long long gSeat = sqlite3_column_int64(tkStmt, 5);

                    InvTkRow row;
                    row.scStr = cSc ? cSc : "";
                    row.gheStr = cGhe ? cGhe : "";
                    row.phimStr = (cPhim && cPhim[0] != '\0') ? cPhim : "Suất chiếu tại rạp";
                    row.loaiStr = cLoai ? cLoai : "";
                    row.storedPrice = gGia;
                    row.seatPrice = gSeat;
                    sumStoredTk += gGia;
                    sumSeatTk += gSeat;
                    invTkRows.push_back(row);
                }
            }

            // Only recover pre-discount seat price when tienGoc snapshot proves stored giaVeThucTe was prorated
            bool useGrossSeatPrice = (invPtr->tienGoc > 0 &&
                                      sumStoredTk + invGrossFb < invPtr->tienGoc &&
                                      sumSeatTk > 0 &&
                                      sumSeatTk + invGrossFb == invPtr->tienGoc);

            for (const auto& tk : invTkRows) {
                long long effectiveTkPrice = useGrossSeatPrice ? tk.seatPrice : tk.storedPrice;
                rawTicketRev += effectiveTkPrice;
                invTicketRevMap[hdId] += effectiveTkPrice;
                totalTickets++;

                bool isSw = (tk.loaiStr == "Couple" || tk.loaiStr == "Sweetbox" || tk.gheStr.find('-') != std::string::npos || tk.gheStr.rfind("SW", 0) == 0);
                bool isVip = (!isSw && (tk.loaiStr == "VIP" || tk.loaiStr == "IMAX" || tk.loaiStr == "4DX" || tk.gheStr.rfind("VIP", 0) == 0));

                if (isSw) swCnt++;
                else if (isVip) vipCnt++;
                else stdCnt++;

                auto& ma = movieAggMap[tk.phimStr];
                ma.title = tk.phimStr;
                if (!tk.scStr.empty()) ma.showtimes.insert(tk.scStr);
                ma.total++;
                if (isSw) ma.sw++;
                else if (isVip) ma.vip++;
                else ma.std++;
                ma.rev += effectiveTkPrice;
            }
        }

        if (tkPrepared) sqlite3_finalize(tkStmt);
        if (fbPrepared) sqlite3_finalize(fbStmt);

        // Keep ticket revenue and F&B revenue strictly derived from the exact matched valid invoices
        // so Doanh thu vé === sum(Doanh thu theo suất chiếu) and F&B is never misclassified into tickets.
        p.doanhThuVe = rawTicketRev;
        p.tongSoVe = totalTickets;
        p.veVip = vipCnt;
        p.veThuong = stdCnt;
        p.veSweetbox = swCnt;
        p.doanhThuFnb = rawFnbRev;
        p.soComboMonLe = fnbQtyTotal;

        // Validate and sum voucher discounts strictly PER INVOICE against each invoice's own eligible value
        // (never comparing a single invoice's discount against shift-wide total revenue).
        if (!p.coDuLieuNguon) {
            p.voucherGiamGia = 0;
            p.soLuotVoucher = 0;
            p.voucherDataVerified = false;
            voucherAgg.clear();
        } else {
            for (const RawInv* invPtr : matchedInvs) {
                const RawInv& inv = *invPtr;
                long long ownTicketRev = invTicketRevMap[inv.maHD];
                long long ownFnbRev = invFnbRevMap[inv.maHD];
                long long ownEligible = (inv.tienGoc > 0)
                    ? inv.tienGoc
                    : ((ownTicketRev > 0) ? ownTicketRev : (ownTicketRev + ownFnbRev));

                if (hasVoucherUsageTable) {
                    auto vuIt = voucherUsageByInvoice.find(inv.maHD);
                    if (vuIt != voucherUsageByInvoice.end()) {
                        for (const auto& vu : vuIt->second) {
                            const auto promo = promotionInfoById.find(vu.maKhuyenMai);
                            long long promoCap = (promo != promotionInfoById.end()) ? promo->second.mucGiamToiDa : 0;
                            if (vu.soTienGiam <= 0 || ownEligible <= 0 || vu.soTienGiam > ownEligible ||
                                (promoCap > 0 && vu.soTienGiam > promoCap)) {
                                p.voucherDataVerified = false;
                                continue;
                            }
                            p.voucherGiamGia += vu.soTienGiam;
                            p.soLuotVoucher++;
                            AdminVoucherStat& v = voucherAgg[vu.maKhuyenMai];
                            v.maKhuyenMai = vu.maKhuyenMai;
                            v.tenKhuyenMai = !vu.tenKhuyenMai.empty() ? vu.tenKhuyenMai : "Tên chưa xác định";
                            v.maCode = vu.maCode;
                            v.tienGiam += vu.soTienGiam;
                            v.soLuot++;
                        }
                    }
                } else if (inv.tienGiamVoucher > 0 && !inv.maKhuyenMai.empty()) {
                    const auto promo = promotionInfoById.find(inv.maKhuyenMai);
                    long long promoCap = (promo != promotionInfoById.end()) ? promo->second.mucGiamToiDa : 0;
                    if (ownEligible <= 0 || inv.tienGiamVoucher > ownEligible ||
                        (promoCap > 0 && inv.tienGiamVoucher > promoCap)) {
                        p.voucherDataVerified = false;
                        continue;
                    }
                    p.voucherGiamGia += inv.tienGiamVoucher;
                    p.soLuotVoucher++;
                    AdminVoucherStat& v = voucherAgg[inv.maKhuyenMai];
                    v.maKhuyenMai = inv.maKhuyenMai;
                    if (promo != promotionInfoById.end()) {
                        v.tenKhuyenMai = !promo->second.tenKhuyenMai.empty() ? promo->second.tenKhuyenMai : inv.tenVoucher;
                        v.maCode = promo->second.maCode;
                    } else {
                        v.tenKhuyenMai = !inv.tenVoucher.empty() ? inv.tenVoucher : "Tên chưa xác định";
                    }
                    v.tienGiam += inv.tienGiamVoucher;
                    v.soLuot++;
                }
            }
            if (!p.voucherDataVerified) {
                p.voucherGiamGia = 0;
                p.soLuotVoucher = 0;
                voucherAgg.clear();
            }
        }
        for (const auto& kv : voucherAgg) {
            p.vouchers.push_back(kv.second);
        }

        for (const auto& kv : movieAggMap) {
            const auto& ma = kv.second;
            AdminShiftMovieStat ms;
            ms.title = ma.title;
            int scCount = std::max(1, static_cast<int>(ma.showtimes.size()));
            ms.detail = std::to_string(scCount) + " suất  •  " + std::to_string(ma.total) + " vé";
            ms.revenueVal = ma.rev;
            ms.revenue = formatDongShort(ma.rev);
            double pct = (p.tongSoVe > 0) ? (ma.total * 100.0 / p.tongSoVe) : 0.0;
            char pctBuf[32];
            std::snprintf(pctBuf, sizeof(pctBuf), "%.1f%% vé", pct);
            ms.share = pctBuf;
            ms.highlightShare = (pct >= 40.0);
            p.mvStats.push_back(ms);
        }
        std::sort(p.mvStats.begin(), p.mvStats.end(), [](const AdminShiftMovieStat& a, const AdminShiftMovieStat& b) {
            return a.revenueVal > b.revenueVal;
        });

        for (const auto& kv : fnbItemAgg) {
            AdminTopFnbStat fs;
            fs.qtyVal = kv.second.qty;
            fs.revVal = kv.second.rev;
            fs.qty = std::to_string(kv.second.qty) + " phần";
            fs.name = kv.first;
            p.topFnbs.push_back(fs);
        }
        std::sort(p.topFnbs.begin(), p.topFnbs.end(), [](const AdminTopFnbStat& a, const AdminTopFnbStat& b) {
            if (a.qtyVal != b.qtyVal) return a.qtyVal > b.qtyVal;
            return a.revVal > b.revVal;
        });

        result.push_back(p);
    }

    std::sort(s_cachedHistoryRecords.begin(), s_cachedHistoryRecords.end(), compareShiftRecordDesc);
    sqlite3_close(dbConn);
    return result;
}

void CinemaUIApp::syncShiftReportLayout(float viewW, float viewH) {
    float safeW = std::max(1100.f, viewW);
    float safeH = std::max(760.f, viewH);
    float padX = 20.f;
    float startX = sidebarWidth + padX;
    float contentW = std::max(800.f, safeW - startX - padX);

    if ((currentUserRole == "Admin" || currentUserRole == "Khách") && !adminShowHistorySubView) {
        // Header action buttons (right side of top card, y = 16, h = 84)
        float btnH = 40.f;
        float btnY = 16.f + (84.f - btnH) * 0.5f;
        float btnGap = 10.f;
        float wRefresh = 112.f;
        float wHistory = 104.f;
        float wCycle = 128.f;

        float xRefresh = startX + contentW - 18.f - wRefresh;
        float xHistory = xRefresh - btnGap - wHistory;
        float xCycle = xHistory - btnGap - wCycle;

        if (btnAdminShiftRefresh) {
            btnAdminShiftRefresh->setPosition(sf::Vector2f(xRefresh, btnY));
            btnAdminShiftRefresh->setSize(sf::Vector2f(wRefresh, btnH));
        }
        if (btnAdminShiftHistory) {
            btnAdminShiftHistory->setText("Lịch sử");
            btnAdminShiftHistory->setPosition(sf::Vector2f(xHistory, btnY));
            btnAdminShiftHistory->setSize(sf::Vector2f(wHistory, btnH));
        }
        if (btnAdminShiftExit) {
            btnAdminShiftExit->setPosition(sf::Vector2f(xCycle, btnY));
            btnAdminShiftExit->setSize(sf::Vector2f(wCycle, btnH));
        }

        // Waiting-state CTA button (centered in empty state card)
        if (btnAdminOpenShiftPicker) {
            float openW = 220.f;
            float openH = 44.f;
            btnAdminOpenShiftPicker->setPosition(sf::Vector2f(std::round(startX + (contentW - openW) * 0.5f), 120.f + 172.f));
            btnAdminOpenShiftPicker->setSize(sf::Vector2f(openW, openH));
        }

        // Shift Picker Modal Search Input
        if (inputAdminShiftSearch) {
            float mW = std::min(880.f, safeW - 80.f);
            float mH = std::min(580.f, safeH - 80.f);
            float mX = std::round((safeW - mW) * 0.5f);
            float mY = std::round((safeH - mH) * 0.5f);
            float searchW = std::min(280.f, std::max(180.f, mW * 0.32f));
            inputAdminShiftSearch->setPosition(sf::Vector2f(mX + mW - 24.f - searchW, mY + 68.f));
            inputAdminShiftSearch->setSize(sf::Vector2f(searchW, 38.f));
        }

        // Main 2-column body (y = 254 .. safeH - 16)
        float bodyY = 254.f;
        float bodyH = std::max(500.f, safeH - bodyY - 16.f);
        float colGap = 16.f;
        float leftW = std::round((contentW - colGap) * 0.575f);

        float payCardH = std::round(bodyH * 0.565f);
        float handCardY = bodyY + payCardH + 14.f;
        float handCardH = std::max(210.f, bodyH - payCardH - 14.f);

        float innerX = startX + 20.f;
        float innerW = leftW - 40.f;
        float fieldGap = 16.f;
        float fieldW = (innerW - fieldGap) * 0.5f;
        float inputY = handCardY + 86.f;
        float inputH = 44.f;

        if (adminNextCashierDropdown) {
            adminNextCashierDropdown->setPosition(sf::Vector2f(innerX, inputY));
            adminNextCashierDropdown->setSize(sf::Vector2f(fieldW, inputH));
            adminNextCashierDropdown->setOpenUpward(true);
        }
        if (inputAdminManagerPin) {
            inputAdminManagerPin->setPosition(sf::Vector2f(innerX + fieldW + fieldGap, inputY));
            inputAdminManagerPin->setSize(sf::Vector2f(fieldW, inputH));
        }

        float actBtnH = 46.f;
        float actBtnY = handCardY + handCardH - actBtnH - 18.f;
        float actGap = 12.f;
        float wHandover = std::round((innerW - 2.f * actGap) * 0.38f);
        float wApprove = std::round((innerW - 2.f * actGap) * 0.34f);
        float wReject = innerW - 2.f * actGap - wHandover - wApprove;

        if (btnAdminCashierHandover) {
            btnAdminCashierHandover->setPosition(sf::Vector2f(innerX, actBtnY));
            btnAdminCashierHandover->setSize(sf::Vector2f(wHandover, actBtnH));
        }
        if (btnAdminManagerApprove) {
            btnAdminManagerApprove->setPosition(sf::Vector2f(innerX + wHandover + actGap, actBtnY));
            btnAdminManagerApprove->setSize(sf::Vector2f(wApprove, actBtnH));
        }
        if (btnAdminManagerReject) {
            btnAdminManagerReject->setPosition(sf::Vector2f(innerX + wHandover + actGap + wApprove + actGap, actBtnY));
            btnAdminManagerReject->setSize(sf::Vector2f(wReject, actBtnH));
        }
    } else {
        // Mode B: Staff Shift Audit / Admin History Subview
        float btnH = 40.f;
        float btnY = 26.f;
        float btnGap = 10.f;
        float wRefresh = 112.f;
        float wExport = 152.f;
        float wBack = 156.f;

        float xRefresh = startX + contentW - 18.f - wRefresh;
        float xExport = xRefresh - btnGap - wExport;
        float xBack = xExport - btnGap - wBack;

        bool isStaffShiftMode = (currentUserRole == "Staff");
        if (btnShiftRefresh) {
            btnShiftRefresh->setPosition(sf::Vector2f(xRefresh, btnY));
            btnShiftRefresh->setSize(sf::Vector2f(wRefresh, btnH));
            btnShiftRefresh->setFontSize(Theme::scaleFont(isStaffShiftMode ? 17 : 14));
        }
        if (btnShiftExportReport) {
            btnShiftExportReport->setPosition(sf::Vector2f(xExport, btnY));
            btnShiftExportReport->setSize(sf::Vector2f(wExport, btnH));
        }
        if (btnAdminShiftHistory) {
            btnAdminShiftHistory->setText("← Đối soát ca");
            btnAdminShiftHistory->setPosition(sf::Vector2f(xBack, btnY));
            btnAdminShiftHistory->setSize(sf::Vector2f(wBack, btnH));
        }

        float leftCardW = std::min(436.f, std::round(contentW * 0.31f));
        float topLeftCardY = 248.f;
        if (inputShiftActualCash) {
            inputShiftActualCash->setPosition(sf::Vector2f(startX + 20.f, topLeftCardY + 98.f));
            inputShiftActualCash->setSize(sf::Vector2f(leftCardW - 40.f, 44.f));
            inputShiftActualCash->setFontSize(Theme::scaleFont(isStaffShiftMode ? 17 : 14));
        }
        if (btnShiftOpenShift) {
            btnShiftOpenShift->setPosition(sf::Vector2f(startX + 20.f, topLeftCardY + 148.f));
            btnShiftOpenShift->setSize(sf::Vector2f(leftCardW - 40.f, 46.f));
            btnShiftOpenShift->setFontSize(Theme::scaleFont(18));
        }
        float bGap = 12.f;
        float bW = (leftCardW - 40.f - bGap) * 0.5f;
        if (btnShiftCalculate) {
            btnShiftCalculate->setPosition(sf::Vector2f(startX + 20.f, topLeftCardY + 158.f));
            btnShiftCalculate->setSize(sf::Vector2f(bW, 44.f));
            btnShiftCalculate->setFontSize(Theme::scaleFont(isStaffShiftMode ? 17 : 14));
        }
        if (btnShiftCloseShift) {
            btnShiftCloseShift->setPosition(sf::Vector2f(startX + 20.f + bW + bGap, topLeftCardY + 158.f));
            btnShiftCloseShift->setSize(sf::Vector2f(bW, 44.f));
            btnShiftCloseShift->setFontSize(Theme::scaleFont(isStaffShiftMode ? 17 : 14));
        }

        float rightPanelX = startX + leftCardW + 16.f;
        float rightPanelW = contentW - leftCardW - 16.f;
        float rightPanelH = std::max(440.f, safeH - topLeftCardY - 24.f);
        float pagY = topLeftCardY + rightPanelH - 46.f;

        if (btnShiftNextPage) {
            btnShiftNextPage->setPosition(sf::Vector2f(rightPanelX + rightPanelW - 76.f, pagY));
            btnShiftNextPage->setSize(sf::Vector2f(56.f, 32.f));
            btnShiftNextPage->setFontSize(Theme::scaleFont(isStaffShiftMode ? 15 : 13));
        }
        if (btnShiftPrevPage) {
            btnShiftPrevPage->setPosition(sf::Vector2f(rightPanelX + rightPanelW - 180.f, pagY));
            btnShiftPrevPage->setSize(sf::Vector2f(62.f, 32.f));
            btnShiftPrevPage->setFontSize(Theme::scaleFont(isStaffShiftMode ? 15 : 13));
        }
    }
}

void CinemaUIApp::setupShiftReportView() {
    shiftCalculatedSysRev = 0;
    shiftCalculatedCashRev = 0;
    shiftCalculatedActualCash = 0;
    shiftCalculatedDiff = 0;
    shiftIsClosed = false;
    shiftCurrentPage = 0;

    adminShiftApproved = false;
    adminShowHistorySubView = false;
    adminSelectedShiftIdx = -1;
    adminSelectedShiftId.clear();
    adminShiftPickerOpen = false;
    adminShiftPickerStatusFilter = 0;
    adminShiftPickerScroll = 0;
    adminShiftPickerHoveredIdx = -1;
    shiftDataLoading = false;
    shiftLoadError.clear();
    shiftStatusBannerMsg.clear();
    shiftStatusBannerIsError = false;
    shiftActionInProgress = false;

    auto setBanner = [this](const std::string& msg, bool isErr) {
        shiftStatusBannerMsg = msg;
        shiftStatusBannerIsError = isErr;
        shiftStatusBannerClock.restart();
    };

    // =========================================================================
    // A. ADMIN SHIFT RECONCILIATION CONTROLS
    // =========================================================================
    btnAdminShiftRefresh = std::make_unique<RoundRectButton>(
        "Làm mới",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(112.f, 40.f),
        ButtonStyle::Primary,
        8.f
    );
    btnAdminShiftRefresh->setFontSize(Theme::scaleFont(14));
    btnAdminShiftRefresh->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(148, 163, 184)
    );
    btnAdminShiftRefresh->setOnClick([this, setBanner]() {
        if (shiftActionInProgress) return;
        shiftActionInProgress = true;
        s_cachedAdminProfiles.clear();
        reloadShiftReportData();
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "LAM_MOI_DOI_SOAT_CA", "Đồng bộ dữ liệu báo cáo kết ca & đối soát doanh thu từ SQLite");
        if (!shiftLoadError.empty()) {
            setBanner(shiftLoadError, true);
        } else {
            setBanner("Đã đồng bộ dữ liệu đối soát mới nhất.", false);
        }
        shiftActionInProgress = false;
    });

    btnAdminShiftExit = std::make_unique<RoundRectButton>(
        "Chọn ca (0)",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(136.f, 40.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnAdminShiftExit->setFontSize(Theme::scaleFont(14));
    btnAdminShiftExit->setCustomColors(
        sf::Color(248, 250, 252),
        sf::Color(241, 245, 249),
        sf::Color(226, 232, 240),
        sf::Color(241, 245, 249)
    );
    btnAdminShiftExit->setTextColor(sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    btnAdminShiftExit->setOutline(1.f, sf::Color(203, 213, 225));
    btnAdminShiftExit->setOnClick([this, setBanner]() {
        if (shiftActionInProgress) return;
        if (s_cachedAdminProfiles.empty()) {
            setBanner("Chưa có ca trực nào trong hệ thống.", false);
            return;
        }
        if (adminNextCashierDropdown) adminNextCashierDropdown->setExpanded(false);
        adminShiftPickerOpen = !adminShiftPickerOpen;
        adminShiftPickerScroll = 0;
        adminShiftPickerHoveredIdx = -1;
    });

    btnAdminOpenShiftPicker = std::make_unique<RoundRectButton>(
        "Mở danh sách ca",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(220.f, 44.f),
        ButtonStyle::Primary,
        8.f
    );
    btnAdminOpenShiftPicker->setFontSize(Theme::scaleFont(14));
    btnAdminOpenShiftPicker->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(148, 163, 184)
    );
    btnAdminOpenShiftPicker->setTextColor(sf::Color::White);
    btnAdminOpenShiftPicker->setOnClick([this, setBanner]() {
        if (s_cachedAdminProfiles.empty()) {
            setBanner("Chưa có ca trực nào trong hệ thống.", false);
            return;
        }
        adminShiftPickerOpen = true;
        adminShiftPickerScroll = 0;
        adminShiftPickerHoveredIdx = -1;
    });

    inputAdminShiftSearch = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(260.f, 38.f),
        "Tìm mã ca, thu ngân...",
        Theme::scaleFont(13)
    );
    inputAdminShiftSearch->setCornerRadius(8.f);
    inputAdminShiftSearch->setColors(
        sf::Color::White,
        sf::Color(203, 213, 225),
        sf::Color(2, 132, 199),
        sf::Color(15, 23, 42),
        sf::Color(148, 163, 184)
    );
    inputAdminShiftSearch->setText("");

    btnAdminShiftHistory = std::make_unique<RoundRectButton>(
        "Lịch sử",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(104.f, 40.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnAdminShiftHistory->setFontSize(Theme::scaleFont(14));
    btnAdminShiftHistory->setCustomColors(
        sf::Color(240, 249, 255),
        sf::Color(224, 242, 254),
        sf::Color(186, 230, 253),
        sf::Color(241, 245, 249)
    );
    btnAdminShiftHistory->setTextColor(sf::Color(3, 105, 161), sf::Color(148, 163, 184));
    btnAdminShiftHistory->setOutline(1.f, sf::Color(186, 230, 253));
    btnAdminShiftHistory->setOnClick([this]() {
        adminShowHistorySubView = !adminShowHistorySubView;
        if (adminNextCashierDropdown) adminNextCashierDropdown->setExpanded(false);
        sf::Vector2f vSz = window.getView().getSize();
        syncShiftReportLayout(vSz.x > 0.f ? vSz.x : 1728.f, vSz.y > 0.f ? vSz.y : 972.f);
    });

    std::vector<std::string> nextCashierOpts = loadHandoverStaffOptionsFromDB();

    adminNextCashierDropdown = std::make_unique<DropdownBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(320.f, 44.f),
        nextCashierOpts,
        nextCashierOpts.empty() ? -1 : 0
    );
    adminNextCashierDropdown->setLightStyle(true);
    adminNextCashierDropdown->setOpenUpward(true);
    adminNextCashierDropdown->setFontSize(Theme::scaleFont(14));
    adminNextCashierDropdown->setItemHeight(40.f);
    adminNextCashierDropdown->setPlaceholder("Chọn nhân viên nhận ca...");

    inputAdminManagerPin = std::make_unique<PasswordField>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(320.f, 44.f),
        "Nhập PIN quản lý...",
        Theme::scaleFont(14)
    );
    inputAdminManagerPin->setColors(
        sf::Color(248, 250, 252),
        sf::Color(203, 213, 225),
        sf::Color(2, 132, 199),
        sf::Color(15, 23, 42),
        sf::Color(100, 116, 139)
    );
    inputAdminManagerPin->setCornerRadius(8.f);
    inputAdminManagerPin->setRightInset(58.f);
    inputAdminManagerPin->setText("");

    btnAdminCashierHandover = std::make_unique<RoundRectButton>(
        "Xác nhận bàn giao",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(240.f, 46.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnAdminCashierHandover->setFontSize(Theme::scaleFont(14));
    btnAdminCashierHandover->setCustomColors(
        sf::Color(248, 250, 252),
        sf::Color(241, 245, 249),
        sf::Color(226, 232, 240),
        sf::Color(241, 245, 249)
    );
    btnAdminCashierHandover->setTextColor(sf::Color(15, 23, 42), sf::Color(148, 163, 184));
    btnAdminCashierHandover->setOutline(1.2f, sf::Color(203, 213, 225));
    btnAdminCashierHandover->setOnClick([this, setBanner]() {
        if (shiftActionInProgress) return;
        if (adminSelectedShiftId.empty() || adminSelectedShiftIdx < 0 || adminSelectedShiftIdx >= static_cast<int>(s_cachedAdminProfiles.size())) {
            setBanner("Vui lòng chọn ca trực trước khi bàn giao.", true);
            return;
        }
        const auto& p = s_cachedAdminProfiles[adminSelectedShiftIdx];

        if (p.trangThai == "DaDuyet") {
            setBanner("Ca " + p.maCa + " đã được duyệt, không thể bàn giao lại.", true);
            return;
        }
        if (p.trangThai == "DangLam") {
            setBanner("Ca " + p.maCa + " đang hoạt động. Cần thu ngân chốt ca trước khi bàn giao.", true);
            return;
        }
        if (p.daKhoa) {
            setBanner("Biên bản bàn giao ca " + p.maCa + " đã được khóa trước đó.", true);
            return;
        }

        std::string nextStaff = adminNextCashierDropdown ? adminNextCashierDropdown->getSelectedValue() : "";
        std::vector<std::string> validStaffOpts = loadHandoverStaffOptionsFromDB();
        if (nextStaff.empty() || std::find(validStaffOpts.begin(), validStaffOpts.end(), nextStaff) == validStaffOpts.end()) {
            if (adminNextCashierDropdown) {
                adminNextCashierDropdown->setOptions(validStaffOpts, validStaffOpts.empty() ? -1 : 0);
            }
            setBanner("Vui lòng chọn nhân viên Staff hợp lệ để nhận ca sau.", true);
            return;
        }

        shiftActionInProgress = true;

        ShiftReport rep(p.maCa, p.maNV, p.thuNgan, p.ngay, p.gioBatDau, p.gioKetThuc, p.tongDoanhThu, p.tienThucTe, p.trangThai, p.daKhoa);
        rep.tinhChenhLech();
        rep.khoaBaoCao();

        bool dbOk = false;
        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
            sqlite3_stmt* stmt = nullptr;
            const char* updSql = "UPDATE shift_managements SET daKhoaBaoCao = 'true' WHERE maCa = ?;";
            if (sqlite3_prepare_v2(dbConn, updSql, -1, &stmt, nullptr) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, p.maCa.c_str(), -1, SQLITE_TRANSIENT);
                dbOk = (sqlite3_step(stmt) == SQLITE_DONE);
                sqlite3_finalize(stmt);
            }
            sqlite3_close(dbConn);
        }

        if (!dbOk) {
            shiftActionInProgress = false;
            setBanner("Lỗi cập nhật trạng thái bàn giao vào CSDL.", true);
            return;
        }

        bool fileOk = false;
        std::ofstream f("DATA/bien_ban_ban_giao_ca.txt");
        if (f.is_open()) {
            f << "=================================================================\n";
            f << "          CINESTAR CINEMA - BIÊN BẢN KẾT CA & BÀN GIAO           \n";
            f << "=================================================================\n";
            f << "Mã ca / Quầy           : " << p.maCa << " - " << p.tenCa << " (" << p.quay << ")\n";
            f << "Thu ngân bàn giao      : " << p.thuNgan << " (" << p.maNV << ")\n";
            f << "Nhân viên nhận ca sau  : " << nextStaff << "\n";
            f << "Khung giờ trực         : " << p.khungGio << " • " << p.ngay << "\n";
            f << "-----------------------------------------------------------------\n";
            f << "1. TỔNG DOANH THU CA (HT)          : " << formatVnd(p.tongDoanhThu) << " (" << p.tongLuotGD << " GD)\n";
            f << "   - Doanh thu vé xem phim         : " << formatVnd(p.doanhThuVe) << " (" << p.tongSoVe << " vé)\n";
            f << "   - Doanh thu bắp nước (F&B)      : " << formatVnd(p.doanhThuFnb) << " (" << p.soComboMonLe << " món)\n";
            f << "   - Voucher / Giảm giá            : " << (p.voucherDataVerified
                ? ("-" + formatVnd(p.voucherGiamGia) + " (" + std::to_string(p.soLuotVoucher) + " lượt)")
                : "Chưa có dữ liệu xác minh trên hóa đơn")
                << "\n";
            for (const auto& v : p.vouchers) {
                f << "     - " << v.tenKhuyenMai
                  << (v.maCode.empty() ? "" : " [" + v.maCode + "]")
                  << " (" << v.maKhuyenMai << "): -" << formatVnd(v.tienGiam)
                  << " (" << v.soLuot << " hóa đơn)\n";
            }
            f << "-----------------------------------------------------------------\n";
            f << "2. ĐỐI SOÁT PHƯƠNG THỨC THANH TOÁN :\n";
            f << "   - Tiền mặt : HT " << formatDongShort(p.tienMatHT) << " | Thực tế " << formatDongShort(p.tienMatThucTe) << " | Lệch " << formatDongShort(p.tienMatThucTe - p.tienMatHT) << "\n";
            f << "   - Quét QR  : HT " << formatDongShort(p.quetQrHT) << " | Thực tế " << formatDongShort(p.quetQrThucTe) << " | Lệch " << formatDongShort(p.quetQrThucTe - p.quetQrHT) << "\n";
            f << "   - Thẻ POS  : HT " << formatDongShort(p.caThePosHT) << " | Thực tế " << formatDongShort(p.caThePosThucTe) << " | Lệch " << formatDongShort(p.caThePosThucTe - p.caThePosHT) << "\n";
            f << "   - Tổng chênh lệch               : " << formatDongShort(p.chenhLech) << "\n";
            f << "=================================================================\n";
            f.close();
            fileOk = true;
        }

        std::string curCa = p.maCa;
        std::string curThuNgan = p.thuNgan;
        long long curTienMat = p.tienMatThucTe;
        reloadShiftReportData();

        ActivityLog::ghiNhan(currentUserId, currentUserRole, "BAN_GIAO_CA", "Thu ngân " + curThuNgan + " lập biên bản bàn giao ca " + curCa + " cho " + nextStaff);
        setBanner(fileOk ? ("Đã khóa & bàn giao ca " + curCa + " cho " + nextStaff) : ("Đã khóa ca " + curCa + " nhưng không xuất được file biên bản."), !fileOk);

        if (confirmPopup) {
            confirmPopup->show(
                "BÀN GIAO CA THÀNH CÔNG",
                "Đã khóa báo cáo ca " + curCa + " và bàn giao cho " + nextStaff + ".\n"
                "• Tiền mặt bàn giao: " + formatDongShort(curTienMat) + "\n"
                + (fileOk ? "• Biên bản: DATA/bien_ban_ban_giao_ca.txt" : "• Cảnh báo: Không thể ghi file biên bản."),
                ButtonStyle::Primary,
                "Đóng",
                ""
            );
        }
        shiftActionInProgress = false;
    });

    btnAdminManagerApprove = std::make_unique<RoundRectButton>(
        "Duyệt ca",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(220.f, 46.f),
        ButtonStyle::Primary,
        8.f
    );
    btnAdminManagerApprove->setFontSize(Theme::scaleFont(14));
    btnAdminManagerApprove->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(203, 213, 225)
    );
    btnAdminManagerApprove->setTextColor(sf::Color::White, sf::Color(100, 116, 139));
    btnAdminManagerApprove->setOnClick([this, setBanner]() {
        if (shiftActionInProgress) return;
        if (currentUserRole != "Admin") {
            setBanner("Chỉ Quản trị viên (Admin) mới có quyền duyệt ca.", true);
            return;
        }
        if (adminSelectedShiftId.empty() || adminSelectedShiftIdx < 0 ||
            adminSelectedShiftIdx >= static_cast<int>(s_cachedAdminProfiles.size()) ||
            s_cachedAdminProfiles[adminSelectedShiftIdx].maCa != adminSelectedShiftId) {
            setBanner("Vui lòng chọn ca trực trước khi duyệt.", true);
            return;
        }
        const auto& p = s_cachedAdminProfiles[adminSelectedShiftIdx];

        if (p.trangThai == "DaDuyet") {
            setBanner("Ca " + p.maCa + " đã được duyệt trước đó.", true);
            return;
        }
        if (p.trangThai == "DangLam") {
            setBanner("Ca " + p.maCa + " đang hoạt động, chưa thể duyệt.", true);
            return;
        }
        if (p.trangThai != "ChoDuyet" && p.trangThai != "YeuCauDieuChinh") {
            setBanner("Trạng thái ca " + p.maCa + " không hợp lệ để duyệt (" + p.trangThai + ").", true);
            return;
        }

        std::string pin = inputAdminManagerPin ? inputAdminManagerPin->getText() : "";
        std::string pinErr;
        if (!verifyAdminManagerPin(pin, pinErr)) {
            setBanner(pinErr, true);
            return;
        }

        shiftActionInProgress = true;

        std::string nextStaff = adminNextCashierDropdown ? adminNextCashierDropdown->getSelectedValue() : "";
        std::string auditTimeStr = getCurrentDateTimeStr();
        std::string approverInfo = currentUserId + " (" + (currentUserName.empty() ? "Admin" : currentUserName) + ")";

        bool dbOk = false;
        std::string dbError;
        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
            bool hasAuditCols = false;
            bool auditColumnsReady = false;
            sqlite3_stmt* columnsStmt = nullptr;
            if (sqlite3_prepare_v2(dbConn, "PRAGMA table_info(shift_managements);", -1, &columnsStmt, nullptr) == SQLITE_OK) {
                bool hasApprover = false;
                bool hasApprovalTime = false;
                int columnResult = SQLITE_OK;
                while ((columnResult = sqlite3_step(columnsStmt)) == SQLITE_ROW) {
                    const char* columnName = reinterpret_cast<const char*>(sqlite3_column_text(columnsStmt, 1));
                    if (columnName && std::string(columnName) == "nguoiDuyet") hasApprover = true;
                    if (columnName && std::string(columnName) == "thoiGianDuyet") hasApprovalTime = true;
                }
                if (columnResult == SQLITE_DONE) {
                    hasAuditCols = hasApprover && hasApprovalTime;
                    auditColumnsReady = true;
                } else {
                    dbError = sqlite3_errmsg(dbConn);
                }
                sqlite3_finalize(columnsStmt);
            } else {
                dbError = sqlite3_errmsg(dbConn);
            }

            sqlite3_stmt* stmt = nullptr;
            const char* updSql = hasAuditCols
                ? "UPDATE shift_managements SET trangThai = 'DaDuyet', daKhoaBaoCao = 'true', nguoiDuyet = ?, thoiGianDuyet = ? WHERE maCa = ? AND trangThai IN ('ChoDuyet','YeuCauDieuChinh');"
                : "UPDATE shift_managements SET trangThai = 'DaDuyet', daKhoaBaoCao = 'true' WHERE maCa = ? AND trangThai IN ('ChoDuyet','YeuCauDieuChinh');";
            if (auditColumnsReady && sqlite3_prepare_v2(dbConn, updSql, -1, &stmt, nullptr) == SQLITE_OK) {
                int codeParam = 1;
                if (hasAuditCols) {
                    sqlite3_bind_text(stmt, 1, approverInfo.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 2, auditTimeStr.c_str(), -1, SQLITE_TRANSIENT);
                    codeParam = 3;
                }
                sqlite3_bind_text(stmt, codeParam, p.maCa.c_str(), -1, SQLITE_TRANSIENT);
                int updateResult = sqlite3_step(stmt);
                int changedRows = sqlite3_changes(dbConn);
                dbOk = (updateResult == SQLITE_DONE && changedRows == 1);
                if (updateResult != SQLITE_DONE) {
                    dbError = std::string("Lỗi thực thi cập nhật duyệt ca: ") + sqlite3_errmsg(dbConn);
                } else if (changedRows > 1) {
                    dbError = "Số dòng cập nhật bất thường (" + std::to_string(changedRows) + " dòng) cho ca " + p.maCa + ".";
                } else if (!dbOk) {
                    sqlite3_stmt* statusStmt = nullptr;
                    if (sqlite3_prepare_v2(dbConn, "SELECT trangThai FROM shift_managements WHERE maCa = ?;", -1, &statusStmt, nullptr) == SQLITE_OK) {
                        sqlite3_bind_text(statusStmt, 1, p.maCa.c_str(), -1, SQLITE_TRANSIENT);
                        int statusResult = sqlite3_step(statusStmt);
                        if (statusResult == SQLITE_ROW) {
                            const char* status = reinterpret_cast<const char*>(sqlite3_column_text(statusStmt, 0));
                            const std::string currentStatus = status ? status : "";
                            if (currentStatus == "DaDuyet") {
                                dbError = "Ca " + p.maCa + " đã được duyệt trước đó.";
                            } else if (currentStatus == "DangLam") {
                                dbError = "Ca " + p.maCa + " đang hoạt động, chưa thể duyệt.";
                            } else {
                                dbError = "Trạng thái ca " + p.maCa + " đã thay đổi hoặc không hợp lệ để duyệt (" + currentStatus + ").";
                            }
                        } else if (statusResult != SQLITE_DONE) {
                            dbError = std::string("Lỗi kiểm tra trạng thái ca: ") + sqlite3_errmsg(dbConn);
                        }
                        sqlite3_finalize(statusStmt);
                    } else {
                        dbError = std::string("Lỗi chuẩn bị kiểm tra trạng thái ca: ") + sqlite3_errmsg(dbConn);
                    }
                    if (dbError.empty()) dbError = "Không tìm thấy ca " + p.maCa + " trong CSDL.";
                }
                sqlite3_finalize(stmt);
            } else if (auditColumnsReady) {
                dbError = std::string("Lỗi chuẩn bị câu lệnh duyệt ca: ") + sqlite3_errmsg(dbConn);
            }
            if (!dbOk && dbError.empty()) dbError = sqlite3_errmsg(dbConn);
            sqlite3_close(dbConn);
        } else {
            dbError = "Không thể mở cơ sở dữ liệu DATA/cinema.db";
            if (dbConn) {
                dbError += std::string(": ") + sqlite3_errmsg(dbConn);
                sqlite3_close(dbConn);
            }
        }

        if (!dbOk) {
            shiftActionInProgress = false;
            reloadShiftReportData();
            setBanner(dbError.empty() ? "Lỗi lưu trạng thái duyệt ca vào CSDL." : dbError, true);
            return;
        }

        if (inputAdminManagerPin) inputAdminManagerPin->setText("");

        std::string approvedCa = p.maCa;
        long long approvedRev = p.tongDoanhThu;
        long long approvedDiff = p.chenhLech;

        reloadShiftReportData();
        adminShiftApproved = (adminSelectedShiftIdx >= 0 &&
                              adminSelectedShiftIdx < static_cast<int>(s_cachedAdminProfiles.size()) &&
                              s_cachedAdminProfiles[adminSelectedShiftIdx].maCa == approvedCa &&
                              s_cachedAdminProfiles[adminSelectedShiftIdx].trangThai == "DaDuyet");

        ActivityLog::ghiNhan(currentUserId, currentUserRole, "DUYET_CA_TRUC", "Quản lý [" + approverInfo + "] duyệt chốt ca & đối soát doanh thu " + approvedCa + " (" + formatVnd(approvedRev) + ") lúc " + auditTimeStr);
        setBanner("Đã duyệt và khóa báo cáo ca " + approvedCa + ".", false);

        if (confirmPopup) {
            confirmPopup->show(
                "DUYỆT CA THÀNH CÔNG",
                "Ca " + approvedCa + " đã được duyệt và khóa sổ.\n"
                "• Doanh thu hệ thống: " + formatDongShort(approvedRev) + "\n"
                "• Chênh lệch: " + formatDongShort(approvedDiff) +
                (nextStaff.empty() ? "" : ("\n• Nhân viên nhận ca: " + nextStaff)),
                ButtonStyle::Primary,
                "Hoàn tất",
                ""
            );
        }
        shiftActionInProgress = false;
    });

    btnAdminManagerReject = std::make_unique<RoundRectButton>(
        "Từ chối",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(170.f, 46.f),
        ButtonStyle::Danger,
        8.f
    );
    btnAdminManagerReject->setFontSize(Theme::scaleFont(14));
    btnAdminManagerReject->setCustomColors(
        sf::Color(220, 38, 38),
        sf::Color(185, 28, 28),
        sf::Color(153, 27, 27),
        sf::Color(203, 213, 225)
    );
    btnAdminManagerReject->setTextColor(sf::Color::White, sf::Color(100, 116, 139));
    btnAdminManagerReject->setOnClick([this, setBanner]() {
        if (shiftActionInProgress) return;
        if (currentUserRole != "Admin") {
            setBanner("Chỉ Quản trị viên (Admin) mới có quyền từ chối ca.", true);
            return;
        }
        if (adminSelectedShiftId.empty() || adminSelectedShiftIdx < 0 || adminSelectedShiftIdx >= static_cast<int>(s_cachedAdminProfiles.size())) {
            setBanner("Vui lòng chọn ca trực trước khi từ chối.", true);
            return;
        }
        const auto& p = s_cachedAdminProfiles[adminSelectedShiftIdx];

        if (p.trangThai == "DaDuyet") {
            setBanner("Ca " + p.maCa + " đã được duyệt, không thể từ chối.", true);
            return;
        }
        if (p.trangThai == "YeuCauDieuChinh") {
            setBanner("Ca " + p.maCa + " đã ở trạng thái yêu cầu điều chỉnh.", true);
            return;
        }
        if (p.trangThai == "DangLam") {
            setBanner("Ca " + p.maCa + " đang hoạt động, chưa thể từ chối.", true);
            return;
        }

        std::string pin = inputAdminManagerPin ? inputAdminManagerPin->getText() : "";
        std::string pinErr;
        if (!verifyAdminManagerPin(pin, pinErr)) {
            setBanner(pinErr, true);
            return;
        }

        shiftActionInProgress = true;

        bool dbOk = false;
        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
            sqlite3_stmt* stmt = nullptr;
            const char* sql = "UPDATE shift_managements SET trangThai = 'YeuCauDieuChinh', daKhoaBaoCao = 'false' WHERE maCa = ?;";
            if (sqlite3_prepare_v2(dbConn, sql, -1, &stmt, nullptr) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, p.maCa.c_str(), -1, SQLITE_TRANSIENT);
                dbOk = (sqlite3_step(stmt) == SQLITE_DONE);
                sqlite3_finalize(stmt);
            }
            sqlite3_close(dbConn);
        }

        if (!dbOk) {
            shiftActionInProgress = false;
            setBanner("Lỗi cập nhật trạng thái từ chối vào CSDL.", true);
            return;
        }

        if (inputAdminManagerPin) inputAdminManagerPin->setText("");

        std::string rejCa = p.maCa;
        adminShiftApproved = false;
        reloadShiftReportData();

        ActivityLog::ghiNhan(currentUserId, currentUserRole, "TU_CHOI_CA", "Quản lý từ chối ca " + rejCa + " và yêu cầu thu ngân kiểm đếm lại");
        setBanner("Đã trả lại ca " + rejCa + " để thu ngân kiểm đếm lại.", false);

        if (confirmPopup) {
            confirmPopup->show(
                "ĐÃ YÊU CẦU ĐIỀU CHỈNH",
                "Ca " + rejCa + " đã chuyển sang trạng thái 'Từ chối / Cần điều chỉnh'.\nThu ngân có thể kiểm đếm lại và nộp lại báo cáo.",
                ButtonStyle::Primary,
                "Đóng",
                ""
            );
        }
        shiftActionInProgress = false;
    });

    // =========================================================================
    // B. STAFF SHIFT REPORT & HISTORY SUBVIEW CONTROLS
    // =========================================================================
    btnShiftExportReport = std::make_unique<RoundRectButton>(
        "Xuất biên bản",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(152.f, 40.f),
        ButtonStyle::Primary,
        8.f
    );
    btnShiftExportReport->setFontSize(Theme::scaleFont(14));
    btnShiftExportReport->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(148, 163, 184)
    );
    btnShiftExportReport->setOnClick([this, setBanner]() {
        std::string activeCashier = !currentUserName.empty() ? currentUserName : currentUserId;
        for (const auto& u : staffUserList) {
            if (u.maNguoiDung == currentUserId && !u.hoTen.empty()) {
                activeCashier = u.hoTen;
                break;
            }
        }

        std::string safeCa = currentShiftId.empty() ? "CA_HIEN_TAI" : currentShiftId;
        std::string sDate = getTodayDateStr();
        std::string cleanDate;
        for (char ch : sDate) if (ch != '/') cleanDate.push_back(ch);
        std::string sTime = getCurrentTimeStr();
        std::string cleanTime;
        for (char ch : sTime) if (ch != ':') cleanTime.push_back(ch);

        std::string dynamicPath = "DATA/bien_ban_chot_ca_" + safeCa + "_" + cleanDate + "_" + cleanTime + ".txt";
        std::vector<std::string> voucherExportLines;
        if (!currentShiftId.empty()) {
            sqlite3* voucherDb = nullptr;
            if (sqlite3_open("DATA/cinema.db", &voucherDb) == SQLITE_OK && voucherDb) {
                sqlite3_stmt* voucherStmt = nullptr;
                const char* voucherSql =
                    "SELECT i.maKhuyenMai, "
                    "COALESCE(p.tenKhuyenMai,'Tên chưa xác định'), "
                    "COALESCE(p.maCode,''), "
                    "SUM(CAST(i.tienGiamVoucher AS INTEGER)), "
                    "COUNT(DISTINCT i.maHoaDon) "
                    "FROM invoices i "
                    "LEFT JOIN promotions p ON p.maKhuyenMai = i.maKhuyenMai "
                    "WHERE i.maCa = ? "
                    "AND i.trangThaiThanhToan IN ('DaThanhToan','DaTra') "
                    "AND i.maKhuyenMai IS NOT NULL "
                    "AND i.maKhuyenMai != '' "
                    "AND COALESCE(i.tienGiamVoucher,0) > 0 "
                    "GROUP BY i.maKhuyenMai,p.tenKhuyenMai,p.maCode "
                    "ORDER BY i.maKhuyenMai;";
                if (sqlite3_prepare_v2(voucherDb, voucherSql, -1, &voucherStmt, nullptr) == SQLITE_OK) {
                    sqlite3_bind_text(voucherStmt, 1, currentShiftId.c_str(), -1, SQLITE_TRANSIENT);
                    while (sqlite3_step(voucherStmt) == SQLITE_ROW) {
                        const char* cId = reinterpret_cast<const char*>(sqlite3_column_text(voucherStmt, 0));
                        const char* cName = reinterpret_cast<const char*>(sqlite3_column_text(voucherStmt, 1));
                        const char* cCode = reinterpret_cast<const char*>(sqlite3_column_text(voucherStmt, 2));
                        long long amount = sqlite3_column_int64(voucherStmt, 3);
                        int count = sqlite3_column_int(voucherStmt, 4);
                        std::string line = "- " + std::string(cName ? cName : "Tên chưa xác định");
                        if (cCode && cCode[0] != '\0') line += " [" + std::string(cCode) + "]";
                        line += " (" + std::string(cId ? cId : "") + "): -" +
                                formatVnd(amount) + " (" + std::to_string(count) + " hóa đơn)";
                        voucherExportLines.push_back(line);
                    }
                    sqlite3_finalize(voucherStmt);
                }
                sqlite3_close(voucherDb);
            }
        }
        auto writeContent = [&](std::ostream& os) {
            os << "=========================================================\n";
            os << "           CINESTAR CINEMA & POS SYSTEM                  \n";
            os << "         BIÊN BẢN CHỐT CA & ĐỐI SOÁT DOANH THU           \n";
            os << "=========================================================\n\n";
            os << "Mã ca làm việc          : " << safeCa << "\n";
            os << "Thu ngân phụ trách      : " << activeCashier << " (" << currentUserId << ")\n";
            os << "Quầy giao dịch          : " << (currentPosTerminal.empty() ? "Quầy POS 01" : currentPosTerminal) << "\n";
            os << "Khung giờ trực          : " << (currentShiftStartTime.empty() ? "--:--" : currentShiftStartTime) << " - " << sTime << "\n";
            os << "Ngày kết toán           : " << sDate << "\n";
            os << "---------------------------------------------------------\n";
            os << "1. Doanh thu hệ thống POS : " << formatVnd(shiftCalculatedSysRev) << "\n";
            os << "2. Doanh thu tiền mặt HT  : " << formatVnd(shiftCalculatedCashRev) << "\n";
            os << "3. Tiền mặt thực tế       : " << formatVnd(shiftCalculatedActualCash) << "\n";
            os << "4. Chênh lệch kiểm quỹ    : " << formatVnd(shiftCalculatedDiff) << "\n";
            os << "5. Trạng thái             : " << (shiftIsClosed ? "Đã khóa sổ (Chờ duyệt)" : "Đang trực") << "\n";
            os << "6. Voucher / Giảm giá     :\n";
            if (voucherExportLines.empty()) {
                os << "   - Không có voucher xác định trên hóa đơn thuộc ca\n";
            } else {
                for (const auto& line : voucherExportLines) os << "   " << line << "\n";
            }
            os << "---------------------------------------------------------\n";
        };

        bool ok = false;
        std::ofstream f(dynamicPath);
        if (f.is_open()) {
            writeContent(f);
            f.close();
            ok = true;
        }
        std::ofstream fDef("DATA/bien_ban_chot_ca.txt");
        if (fDef.is_open()) {
            writeContent(fDef);
            fDef.close();
        }

        ActivityLog::ghiNhan(currentUserId, currentUserRole, "XUAT_BIEN_BAN_CA", "Xuất biên bản ca trực " + safeCa + " ra " + dynamicPath);
        setBanner(ok ? ("Đã xuất biên bản: " + dynamicPath) : "Không thể ghi file biên bản chốt ca.", !ok);
    });

    btnShiftRefresh = std::make_unique<RoundRectButton>(
        "Làm mới",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(112.f, 40.f),
        ButtonStyle::Secondary,
        8.f
    );
    btnShiftRefresh->setFontSize(Theme::scaleFont(14));
    btnShiftRefresh->setCustomColors(
        sf::Color::White,
        sf::Color(248, 250, 252),
        sf::Color(241, 245, 249),
        sf::Color(241, 245, 249)
    );
    btnShiftRefresh->setTextColor(sf::Color(15, 23, 42));
    btnShiftRefresh->setOutline(1.f, sf::Color(203, 213, 225));
    btnShiftRefresh->setOnClick([this, setBanner]() {
        reloadShiftReportData();
        setBanner(shiftLoadError.empty() ? "Đã làm mới dữ liệu ca trực." : shiftLoadError, !shiftLoadError.empty());
    });

    inputShiftActualCash = std::make_unique<UIInputBox>(
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(360.f, 44.f),
        "Nhập tiền mặt thực tế...",
        Theme::scaleFont(14)
    );
    inputShiftActualCash->setColors(
        sf::Color(248, 250, 252),
        sf::Color(203, 213, 225),
        sf::Color(2, 132, 199),
        sf::Color(15, 23, 42),
        sf::Color(100, 116, 139)
    );
    inputShiftActualCash->setCornerRadius(8.f);
    inputShiftActualCash->setRightInset(34.f);
    inputShiftActualCash->setText("");

    btnShiftOpenShift = std::make_unique<RoundRectButton>(
        "Mở ca mới",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(360.f, 46.f),
        ButtonStyle::Primary,
        8.f
    );
    btnShiftOpenShift->setFontSize(Theme::scaleFont(15));
    btnShiftOpenShift->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(203, 213, 225)
    );
    btnShiftOpenShift->setOnClick([this, setBanner]() {
        if (shiftActionInProgress) return;
        if (currentUserRole != "Staff") return;
        if (!currentShiftId.empty() && !shiftIsClosed) {
            setBanner("Bạn đang có ca " + currentShiftId + " đang mở.", true);
            return;
        }

        shiftActionInProgress = true;
        std::string activeCashier = !currentUserName.empty() ? currentUserName : currentUserId;
        for (const auto& u : staffUserList) {
            if (u.maNguoiDung == currentUserId && !u.hoTen.empty()) {
                activeCashier = u.hoTen;
                break;
            }
        }

        std::string newShiftId;
        std::string nowDate = getTodayDateStr();
        std::string nowTime = getCurrentTimeStr();
        bool dbOk = false;

        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
            sqlite3_exec(dbConn, "CREATE INDEX IF NOT EXISTS idx_shift_managements_staff_status ON shift_managements(maNhanVien, trangThai);", nullptr, nullptr, nullptr);

            // Re-check no open shift exists concurrently
            bool alreadyOpen = false;
            sqlite3_stmt* chk = nullptr;
            const char* qChk = "SELECT maCa FROM shift_managements WHERE maNhanVien = ? AND trangThai = 'DangLam' AND COALESCE(daKhoaBaoCao, 'false') != 'true' LIMIT 1;";
            if (sqlite3_prepare_v2(dbConn, qChk, -1, &chk, nullptr) == SQLITE_OK) {
                sqlite3_bind_text(chk, 1, currentUserId.c_str(), -1, SQLITE_TRANSIENT);
                if (sqlite3_step(chk) == SQLITE_ROW) alreadyOpen = true;
                sqlite3_finalize(chk);
            }

            if (!alreadyOpen) {
                int maxCa = 0;
                std::set<std::string> existingCaIds;
                auto scanCaQuery = [&](const char* qScan) {
                    sqlite3_stmt* stmtM = nullptr;
                    if (sqlite3_prepare_v2(dbConn, qScan, -1, &stmtM, nullptr) == SQLITE_OK) {
                        while (sqlite3_step(stmtM) == SQLITE_ROW) {
                            const char* t = reinterpret_cast<const char*>(sqlite3_column_text(stmtM, 0));
                            if (!t) continue;
                            std::string s(t);
                            existingCaIds.insert(s);
                            if (s.size() > 2 && s.rfind("CA", 0) == 0) {
                                std::string numPart = s.substr(2);
                                bool allDig = !numPart.empty() && std::all_of(numPart.begin(), numPart.end(),
                                    [](unsigned char ch) { return std::isdigit(ch) != 0; });
                                if (allDig) {
                                    try {
                                        int v = std::stoi(numPart);
                                        if (v > maxCa) maxCa = v;
                                    } catch (...) {}
                                }
                            }
                        }
                        sqlite3_finalize(stmtM);
                    }
                };
                scanCaQuery("SELECT maCa FROM shift_managements;");
                scanCaQuery("SELECT maCa FROM shift_invoice_links;");
                int candCa = maxCa + 1;
                while (true) {
                    char caBuf[32];
                    std::snprintf(caBuf, sizeof(caBuf), "CA%02d", candCa++);
                    if (existingCaIds.find(caBuf) == existingCaIds.end()) {
                        newShiftId = caBuf;
                        break;
                    }
                }

                sqlite3_stmt* ins = nullptr;
                const char* qIns =
                    "INSERT INTO shift_managements (maCa, maNhanVien, tenNhanVien, ngayLam, gioBatDau, gioKetThuc, doanhThuHeThong, tienThucTe, chenhLech, trangThai, daKhoaBaoCao) "
                    "VALUES (?, ?, ?, ?, ?, 'Đang trực', '0', '0', '0', 'DangLam', 'false');";
                if (sqlite3_prepare_v2(dbConn, qIns, -1, &ins, nullptr) == SQLITE_OK) {
                    sqlite3_bind_text(ins, 1, newShiftId.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(ins, 2, currentUserId.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(ins, 3, activeCashier.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(ins, 4, nowDate.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(ins, 5, nowTime.c_str(), -1, SQLITE_TRANSIENT);
                    dbOk = (sqlite3_step(ins) == SQLITE_DONE);
                    sqlite3_finalize(ins);
                }
            }
            sqlite3_close(dbConn);
        }

        if (!dbOk) {
            shiftActionInProgress = false;
            reloadShiftReportData();
            setBanner("Không thể mở ca mới. Vui lòng thử lại.", true);
            return;
        }

        currentPosTerminal = "Quầy POS 01";
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "MO_CA_TRUC", "Mở ca trực mới " + newShiftId + " lúc " + nowTime + " ngày " + nowDate);
        reloadShiftReportData();
        setBanner("Đã mở ca " + newShiftId + " lúc " + nowTime.substr(0, 5) + ".", false);
        shiftActionInProgress = false;
    });

    btnShiftCalculate = std::make_unique<RoundRectButton>(
        "Đối soát quỹ",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(180.f, 44.f),
        ButtonStyle::Primary,
        8.f
    );
    btnShiftCalculate->setFontSize(Theme::scaleFont(14));
    btnShiftCalculate->setCustomColors(
        sf::Color(2, 132, 199),
        sf::Color(3, 105, 161),
        sf::Color(7, 89, 133),
        sf::Color(203, 213, 225)
    );
    btnShiftCalculate->setOnClick([this, setBanner]() {
        if (currentShiftId.empty() || shiftIsClosed) {
            setBanner("Chưa có ca đang mở để đối soát.", true);
            return;
        }
        std::string raw = inputShiftActualCash ? inputShiftActualCash->getText() : "";
        long long parsedCash = 0;
        std::string err;
        if (!parseCashInputStrict(raw, parsedCash, err)) {
            setBanner(err, true);
            return;
        }
        shiftCalculatedActualCash = parsedCash;
        shiftCalculatedDiff = shiftCalculatedActualCash - shiftCalculatedCashRev;
        setBanner("Chênh lệch = " + formatSignedDong(shiftCalculatedDiff), shiftCalculatedDiff != 0);
    });

    btnShiftCloseShift = std::make_unique<RoundRectButton>(
        "Khóa sổ & Chốt ca",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(180.f, 44.f),
        ButtonStyle::Success,
        8.f
    );
    btnShiftCloseShift->setFontSize(Theme::scaleFont(14));
    btnShiftCloseShift->setCustomColors(
        sf::Color(5, 150, 105),
        sf::Color(4, 120, 87),
        sf::Color(6, 95, 70),
        sf::Color(203, 213, 225)
    );
    btnShiftCloseShift->setOnClick([this, setBanner]() {
        if (shiftActionInProgress) return;
        if (currentShiftId.empty() || shiftIsClosed) {
            setBanner("Chưa có ca trực đang mở để khóa sổ.", true);
            return;
        }

        std::string raw = inputShiftActualCash ? inputShiftActualCash->getText() : "";
        long long parsedCash = 0;
        std::string err;
        if (!parseCashInputStrict(raw, parsedCash, err)) {
            setBanner(err, true);
            return;
        }

        shiftActionInProgress = true;
        shiftCalculatedActualCash = parsedCash;
        long long nonCashRev = std::max(0LL, shiftCalculatedSysRev - shiftCalculatedCashRev);
        long long totalActualReceived = shiftCalculatedActualCash + nonCashRev;
        shiftCalculatedDiff = totalActualReceived - shiftCalculatedSysRev;
        std::string closedShiftId = currentShiftId;
        long long closedSysRev = shiftCalculatedSysRev;
        long long closedActualCash = shiftCalculatedActualCash;
        long long closedDiff = shiftCalculatedDiff;

        bool dbOk = false;
        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
            std::string nowTimeStr = getCurrentTimeStr();
            std::string sysStr = std::to_string(closedSysRev);
            std::string actStr = std::to_string(totalActualReceived);
            std::string diffStr = std::to_string(closedDiff);

            sqlite3_stmt* uStmt = nullptr;
            const char* qUpd =
                "UPDATE shift_managements "
                "SET gioKetThuc = ?, doanhThuHeThong = ?, tienThucTe = ?, chenhLech = ?, trangThai = 'ChoDuyet', daKhoaBaoCao = 'true' "
                "WHERE maCa = ? AND maNhanVien = ? AND trangThai = 'DangLam';";
            if (sqlite3_prepare_v2(dbConn, qUpd, -1, &uStmt, nullptr) == SQLITE_OK) {
                sqlite3_bind_text(uStmt, 1, nowTimeStr.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(uStmt, 2, sysStr.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(uStmt, 3, actStr.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(uStmt, 4, diffStr.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(uStmt, 5, closedShiftId.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(uStmt, 6, currentUserId.c_str(), -1, SQLITE_TRANSIENT);
                dbOk = (sqlite3_step(uStmt) == SQLITE_DONE && sqlite3_changes(dbConn) > 0);
                sqlite3_finalize(uStmt);
            }
            sqlite3_close(dbConn);
        }

        if (!dbOk) {
            shiftActionInProgress = false;
            setBanner("Lỗi lưu kết quả chốt ca vào CSDL.", true);
            return;
        }

        currentShiftId.clear();
        currentShiftDate.clear();
        currentShiftStartTime.clear();
        shiftIsClosed = true;
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "CHOT_CA_TRUC", "Khóa sổ ca trực " + closedShiftId + " - Doanh thu: " + formatDongShort(closedSysRev));
        reloadShiftReportData();
        setBanner("Đã khóa sổ và gửi duyệt ca " + closedShiftId + ".", false);

        if (confirmPopup) {
            confirmPopup->show(
                "CHỐT CA THÀNH CÔNG",
                "Ca " + closedShiftId + " đã khóa sổ và gửi quản lý duyệt.\n"
                "• Doanh thu hệ thống: " + formatDongShort(closedSysRev) + "\n"
                "• Tiền mặt thực tế: " + formatDongShort(closedActualCash) + "\n"
                "• Chênh lệch quỹ: " + formatSignedDong(closedDiff),
                ButtonStyle::Primary,
                "Hoàn tất",
                ""
            );
        }
        shiftActionInProgress = false;
    });

    btnShiftPrevPage = std::make_unique<RoundRectButton>(
        "Trước",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(62.f, 32.f),
        ButtonStyle::Secondary,
        6.f
    );
    btnShiftPrevPage->setFontSize(Theme::scaleFont(13));
    btnShiftPrevPage->setCustomColors(
        sf::Color::White,
        sf::Color(241, 245, 249),
        sf::Color(226, 232, 240),
        sf::Color(248, 250, 252)
    );
    btnShiftPrevPage->setTextColor(sf::Color(30, 41, 59), sf::Color(148, 163, 184));
    btnShiftPrevPage->setOutline(1.f, sf::Color(203, 213, 225));
    btnShiftPrevPage->setOnClick([this]() {
        if (shiftCurrentPage > 0) shiftCurrentPage--;
    });

    btnShiftNextPage = std::make_unique<RoundRectButton>(
        "Sau",
        sf::Vector2f(0.f, 0.f),
        sf::Vector2f(56.f, 32.f),
        ButtonStyle::Secondary,
        6.f
    );
    btnShiftNextPage->setFontSize(Theme::scaleFont(13));
    btnShiftNextPage->setCustomColors(
        sf::Color::White,
        sf::Color(241, 245, 249),
        sf::Color(226, 232, 240),
        sf::Color(248, 250, 252)
    );
    btnShiftNextPage->setTextColor(sf::Color(30, 41, 59), sf::Color(148, 163, 184));
    btnShiftNextPage->setOutline(1.f, sf::Color(203, 213, 225));
    btnShiftNextPage->setOnClick([this]() {
        shiftCurrentPage++;
    });

    syncShiftReportLayout(1728.f, 972.f);
    reloadShiftReportData();
}

void CinemaUIApp::reloadShiftReportData() {
    shiftDataLoading = true;
    shiftLoadError.clear();

    // 1. Refresh Admin shift profiles & history from SQLite
    std::string dbErr;
    s_cachedAdminProfiles = loadAdminShiftProfilesFromDB(dbErr);
    if (!dbErr.empty()) {
        shiftLoadError = dbErr;
    }

    if (s_cachedAdminProfiles.empty() || adminSelectedShiftId.empty()) {
        adminSelectedShiftIdx = -1;
        adminShiftApproved = false;
    } else {
        int foundIdx = -1;
        for (size_t i = 0; i < s_cachedAdminProfiles.size(); ++i) {
            if (s_cachedAdminProfiles[i].maCa == adminSelectedShiftId) {
                foundIdx = static_cast<int>(i);
                break;
            }
        }
        if (foundIdx < 0) {
            adminSelectedShiftId.clear();
            adminSelectedShiftIdx = -1;
            adminShiftApproved = false;
        } else {
            adminSelectedShiftIdx = foundIdx;
            adminShiftApproved = (s_cachedAdminProfiles[adminSelectedShiftIdx].trangThai == "DaDuyet");
        }
    }

    // Refresh next cashier dropdown strictly with active Staff accounts from SQLite (never Admin)
    if (adminNextCashierDropdown) {
        std::string prevSelected = adminNextCashierDropdown->getSelectedValue();
        std::vector<std::string> nextCashierOpts = loadHandoverStaffOptionsFromDB();
        int newSel = nextCashierOpts.empty() ? -1 : 0;
        if (!prevSelected.empty()) {
            for (size_t i = 0; i < nextCashierOpts.size(); ++i) {
                if (nextCashierOpts[i] == prevSelected) {
                    newSel = static_cast<int>(i);
                    break;
                }
            }
        }
        adminNextCashierDropdown->setOptions(nextCashierOpts, newSel);
    }

    // 2. Identify strictly OPEN (DangLam) shift for logged-in Staff & load Staff-scoped history
    s_cachedStaffHistoryRecords.clear();
    if (currentUserRole == "Staff" && !currentUserId.empty()) {
        std::string staffHistErr;
        s_cachedStaffHistoryRecords = loadStaffShiftHistoryFromDB(currentUserId, staffHistErr);
        if (!staffHistErr.empty() && shiftLoadError.empty()) {
            shiftLoadError = staffHistErr;
        }
    }

    currentShiftId.clear();
    currentShiftDate.clear();
    currentShiftStartTime.clear();
    shiftIsClosed = true;

    long long shiftTotalRev = 0;
    long long shiftCashRev = 0;

    if (currentUserRole == "Staff" && !currentUserId.empty()) {
        sqlite3* dbConn = nullptr;
        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK && dbConn) {
            sqlite3_stmt* shCheck = nullptr;
            const char* qSh =
                "SELECT maCa, ngayLam, gioBatDau FROM shift_managements "
                "WHERE maNhanVien = ? AND trangThai = 'DangLam' AND COALESCE(daKhoaBaoCao, 'false') != 'true' "
                "ORDER BY maCa DESC LIMIT 1;";
            if (sqlite3_prepare_v2(dbConn, qSh, -1, &shCheck, nullptr) == SQLITE_OK) {
                sqlite3_bind_text(shCheck, 1, currentUserId.c_str(), -1, SQLITE_TRANSIENT);
                if (sqlite3_step(shCheck) == SQLITE_ROW) {
                    const char* cCa = reinterpret_cast<const char*>(sqlite3_column_text(shCheck, 0));
                    const char* cDate = reinterpret_cast<const char*>(sqlite3_column_text(shCheck, 1));
                    const char* cStart = reinterpret_cast<const char*>(sqlite3_column_text(shCheck, 2));
                    if (cCa) currentShiftId = cCa;
                    if (cDate) currentShiftDate = DateFormat::normalizeDate(cDate);
                    if (cStart) currentShiftStartTime = cStart;
                    shiftIsClosed = false;
                }
                sqlite3_finalize(shCheck);
            }

            if (!currentShiftId.empty()) {
                sqlite3_stmt* stmt = nullptr;
                const char* qInv =
                    "SELECT maNhanVien, thoiGianLap, CAST(tongTien AS INTEGER), hinhThucThanhToan, maCa "
                    "FROM invoices WHERE trangThaiThanhToan IN ('DaThanhToan','DaTra') AND maCa = ?;";
                if (sqlite3_prepare_v2(dbConn, qInv, -1, &stmt, nullptr) == SQLITE_OK) {
                    sqlite3_bind_text(stmt, 1, currentShiftId.c_str(), -1, SQLITE_TRANSIENT);
                    while (sqlite3_step(stmt) == SQLITE_ROW) {
                        const char* cNv = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                        const char* cDt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                        long long amt = sqlite3_column_int64(stmt, 2);
                        const char* cMethod = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
                        const char* cCa = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));

                        std::string invCa = cCa ? cCa : "";
                        if (invCa != currentShiftId) continue;

                        shiftTotalRev += amt;
                        std::string method = cMethod ? cMethod : "";
                        if (method == "TienMat" || method == "CASH") {
                            shiftCashRev += amt;
                        }
                    }
                    sqlite3_finalize(stmt);
                }
            }

            sqlite3_close(dbConn);
        }
    }

    shiftCalculatedSysRev = shiftTotalRev;
    shiftCalculatedCashRev = shiftCashRev;
    if (!currentShiftId.empty() && !shiftIsClosed) {
        shiftCalculatedActualCash = shiftCashRev;
        if (inputShiftActualCash) {
            inputShiftActualCash->setText(std::to_string(shiftCalculatedActualCash));
        }
        shiftCalculatedDiff = shiftCalculatedActualCash - shiftCashRev;
    } else {
        shiftCalculatedActualCash = 0;
        shiftCalculatedDiff = 0;
        if (inputShiftActualCash) {
            inputShiftActualCash->setText("");
        }
    }
    shiftDataLoading = false;
}

static std::string formatSignedDiffVnd(long long diff) {
    if (diff == 0) return "0 đ";
    if (diff > 0) return "+" + formatDongShort(diff);
    return "-" + formatDongShort(-diff);
}

static std::string stripVietnameseShiftAccents(const std::string& s) {
    static const std::pair<const char*, char> kMap[] = {
        {"á",'a'},{"à",'a'},{"ả",'a'},{"ã",'a'},{"ạ",'a'},{"ă",'a'},{"ắ",'a'},{"ằ",'a'},{"ẳ",'a'},{"ẵ",'a'},{"ặ",'a'},{"â",'a'},{"ấ",'a'},{"ầ",'a'},{"ẩ",'a'},{"ẫ",'a'},{"ậ",'a'},
        {"Á",'a'},{"À",'a'},{"Ả",'a'},{"Ã",'a'},{"Ạ",'a'},{"Ă",'a'},{"Ắ",'a'},{"Ằ",'a'},{"Ẳ",'a'},{"Ẵ",'a'},{"Ặ",'a'},{"Â",'a'},{"Ấ",'a'},{"Ầ",'a'},{"Ẩ",'a'},{"Ẫ",'a'},{"Ậ",'a'},
        {"đ",'d'},{"Đ",'d'},
        {"é",'e'},{"è",'e'},{"ẻ",'e'},{"ẽ",'e'},{"ẹ",'e'},{"ê",'e'},{"ế",'e'},{"ề",'e'},{"ể",'e'},{"ễ",'e'},{"ệ",'e'},
        {"É",'e'},{"È",'e'},{"Ẻ",'e'},{"Ẽ",'e'},{"Ẹ",'e'},{"Ê",'e'},{"Ế",'e'},{"Ề",'e'},{"Ể",'e'},{"Ễ",'e'},{"Ệ",'e'},
        {"í",'i'},{"ì",'i'},{"ỉ",'i'},{"ĩ",'i'},{"ị",'i'},{"Í",'i'},{"Ì",'i'},{"Ỉ",'i'},{"Ĩ",'i'},{"Ị",'i'},
        {"ó",'o'},{"ò",'o'},{"ỏ",'o'},{"õ",'o'},{"ọ",'o'},{"ô",'o'},{"ố",'o'},{"ồ",'o'},{"ổ",'o'},{"ỗ",'o'},{"ộ",'o'},{"ơ",'o'},{"ớ",'o'},{"ờ",'o'},{"ở",'o'},{"ỡ",'o'},{"ợ",'o'},
        {"Ó",'o'},{"Ò",'o'},{"Ỏ",'o'},{"Õ",'o'},{"Ọ",'o'},{"Ô",'o'},{"Ố",'o'},{"Ồ",'o'},{"Ổ",'o'},{"Ỗ",'o'},{"Ộ",'o'},{"Ơ",'o'},{"Ớ",'o'},{"Ờ",'o'},{"Ở",'o'},{"Ỡ",'o'},{"Ợ",'o'},
        {"ú",'u'},{"ù",'u'},{"ủ",'u'},{"ũ",'u'},{"ụ",'u'},{"ư",'u'},{"ứ",'u'},{"ừ",'u'},{"ử",'u'},{"ữ",'u'},{"ự",'u'},
        {"Ú",'u'},{"Ù",'u'},{"Ủ",'u'},{"Ũ",'u'},{"Ụ",'u'},{"Ư",'u'},{"Ứ",'u'},{"Ừ",'u'},{"Ử",'u'},{"Ữ",'u'},{"Ự",'u'},
        {"ý",'y'},{"ỳ",'y'},{"ỷ",'y'},{"ỹ",'y'},{"ỵ",'y'},{"Ý",'y'},{"Ỳ",'y'},{"Ỷ",'y'},{"Ỹ",'y'},{"Ỵ",'y'}
    };
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out.push_back(static_cast<char>(std::tolower(c)));
            ++i;
            continue;
        }
        bool matched = false;
        for (const auto& kv : kMap) {
            std::string key(kv.first);
            if (i + key.size() <= s.size() && s.compare(i, key.size(), key) == 0) {
                out.push_back(kv.second);
                i += key.size();
                matched = true;
                break;
            }
        }
        if (!matched) {
            out.push_back(static_cast<char>(c));
            ++i;
        }
    }
    return out;
}

static std::string normalizeShiftSearchText(const std::string& raw) {
    std::string noAccent = stripVietnameseShiftAccents(raw);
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

static std::vector<int> getFilteredAdminShiftIndices(int statusFilter, const std::string& searchRaw) {
    std::vector<int> indices;
    std::string qNorm = normalizeShiftSearchText(searchRaw);
    for (size_t i = 0; i < s_cachedAdminProfiles.size(); ++i) {
        const auto& p = s_cachedAdminProfiles[i];
        if (statusFilter == 1 && p.trangThai != "DangLam") continue;
        if (statusFilter == 2 && p.trangThai != "ChoDuyet" && p.trangThai != "YeuCauDieuChinh") continue;
        if (statusFilter == 3 && p.trangThai != "DaDuyet") continue;

        if (!qNorm.empty()) {
            std::string hay = normalizeShiftSearchText(p.maCa + " " + p.thuNgan + " " + p.maNV);
            if (hay.find(qNorm) == std::string::npos) continue;
        }
        indices.push_back(static_cast<int>(i));
    }
    return indices;
}

void CinemaUIApp::selectAdminShiftById(const std::string& maCa) {
    adminSelectedShiftId = maCa;
    adminShiftPickerOpen = false;
    adminShiftPickerHoveredIdx = -1;

    // Clear temporary inputs from previous shift
    if (inputAdminManagerPin) {
        inputAdminManagerPin->setText("");
        inputAdminManagerPin->setFocused(false);
    }
    if (adminNextCashierDropdown) {
        adminNextCashierDropdown->setExpanded(false);
        if (!staffUserList.empty()) {
            adminNextCashierDropdown->setSelectedIndex(0);
        }
    }
    shiftStatusBannerMsg.clear();

    // Reload fresh KPIs, payment reconciliation, showtime revenue & F&B from SQLite
    reloadShiftReportData();

    if (adminSelectedShiftIdx >= 0 && adminSelectedShiftIdx < static_cast<int>(s_cachedAdminProfiles.size())) {
        const auto& p = s_cachedAdminProfiles[adminSelectedShiftIdx];
        adminShiftApproved = (p.trangThai == "DaDuyet");
        ActivityLog::ghiNhan(currentUserId, currentUserRole, "CHUYEN_CA_DOI_SOAT",
                             "Chọn đối soát ca " + p.maCa + " (" + p.tenCa + ") - Thu ngân: " + p.thuNgan);
        shiftStatusBannerMsg = "Đang xem " + p.maCa + " (" + p.tenCa + " - " + p.ngay + ")";
        shiftStatusBannerIsError = false;
        shiftStatusBannerClock.restart();
    } else if (!maCa.empty()) {
        shiftStatusBannerMsg = "Ca " + maCa + " không còn tồn tại sau khi tải lại dữ liệu.";
        shiftStatusBannerIsError = true;
        shiftStatusBannerClock.restart();
    }
}

bool CinemaUIApp::handleAdminShiftPickerEvent(const sf::Event& event, sf::Vector2f mousePos) {
    if (!adminShiftPickerOpen) return false;

    sf::Vector2f viewSz = window.getView().getSize();
    float safeW = std::max(1100.f, viewSz.x > 0.f ? viewSz.x : 1728.f);
    float safeH = std::max(760.f, viewSz.y > 0.f ? viewSz.y : 972.f);
    float mW = std::min(880.f, safeW - 80.f);
    float mH = std::min(580.f, safeH - 80.f);
    float mX = std::round((safeW - mW) * 0.5f);
    float mY = std::round((safeH - mH) * 0.5f);

    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
        adminShiftPickerOpen = false;
        if (inputAdminShiftSearch) inputAdminShiftSearch->setFocused(false);
        return true;
    }

    // Search input events inside modal
    if (inputAdminShiftSearch) {
        std::string beforeSearch = inputAdminShiftSearch->getText();
        if (event.type == sf::Event::MouseButtonPressed) {
            inputAdminShiftSearch->handleMouseButtonPressed(event.mouseButton.button, mousePos);
        } else if (event.type == sf::Event::MouseMoved) {
            inputAdminShiftSearch->handleMouseMove(mousePos);
        } else if (event.type == sf::Event::MouseButtonReleased) {
            inputAdminShiftSearch->handleMouseButtonReleased(event.mouseButton.button, mousePos);
        } else if (event.type == sf::Event::TextEntered) {
            inputAdminShiftSearch->handleTextEntered(event.text.unicode);
        } else if (event.type == sf::Event::KeyPressed) {
            inputAdminShiftSearch->handleKeyPressed(event.key);
        }
        if (inputAdminShiftSearch->getText() != beforeSearch) {
            adminShiftPickerScroll = 0;
        }
    }

    std::string searchTxt = inputAdminShiftSearch ? inputAdminShiftSearch->getText() : "";
    std::vector<int> filtered = getFilteredAdminShiftIndices(adminShiftPickerStatusFilter, searchTxt);

    float listY = mY + 154.f;
    float rowH = 54.f;
    float listH = std::max(160.f, mH - 180.f);
    int visibleRows = std::max(1, static_cast<int>(listH / rowH));
    int maxScroll = std::max(0, static_cast<int>(filtered.size()) - visibleRows);
    if (adminShiftPickerScroll > maxScroll) adminShiftPickerScroll = maxScroll;
    if (adminShiftPickerScroll < 0) adminShiftPickerScroll = 0;

    if (event.type == sf::Event::MouseWheelScrolled) {
        if (mousePos.x >= mX && mousePos.x <= mX + mW && mousePos.y >= listY && mousePos.y <= listY + listH) {
            adminShiftPickerScroll -= static_cast<int>(event.mouseWheelScroll.delta);
            adminShiftPickerScroll = std::max(0, std::min(maxScroll, adminShiftPickerScroll));
        }
        return true;
    }

    if (event.type == sf::Event::MouseMoved) {
        adminShiftPickerHoveredIdx = -1;
        if (mousePos.x >= mX + 20.f && mousePos.x <= mX + mW - 20.f &&
            mousePos.y >= listY && mousePos.y < listY + visibleRows * rowH) {
            int rel = static_cast<int>((mousePos.y - listY) / rowH);
            int idx = adminShiftPickerScroll + rel;
            if (idx >= 0 && idx < static_cast<int>(filtered.size())) {
                adminShiftPickerHoveredIdx = idx;
            }
        }
        return true;
    }

    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
        // Click outside modal -> close
        if (mousePos.x < mX || mousePos.x > mX + mW || mousePos.y < mY || mousePos.y > mY + mH) {
            adminShiftPickerOpen = false;
            if (inputAdminShiftSearch) inputAdminShiftSearch->setFocused(false);
            return true;
        }
        // Close [X] button top-right
        float closeX = mX + mW - 46.f;
        float closeY = mY + 18.f;
        if (mousePos.x >= closeX && mousePos.x <= closeX + 30.f && mousePos.y >= closeY && mousePos.y <= closeY + 30.f) {
            adminShiftPickerOpen = false;
            if (inputAdminShiftSearch) inputAdminShiftSearch->setFocused(false);
            return true;
        }

        // Status filter pills (Tất cả, Đang mở, Chờ duyệt, Đã duyệt)
        float pillY = mY + 70.f;
        float pillH = 34.f;
        float pillGap = 8.f;
        float pillWidths[4] = {78.f, 94.f, 98.f, 92.f};
        float px = mX + 24.f;
        for (int i = 0; i < 4; ++i) {
            if (mousePos.x >= px && mousePos.x <= px + pillWidths[i] && mousePos.y >= pillY && mousePos.y <= pillY + pillH) {
                adminShiftPickerStatusFilter = i;
                adminShiftPickerScroll = 0;
                return true;
            }
            px += pillWidths[i] + pillGap;
        }

        // Shift row click
        if (mousePos.x >= mX + 20.f && mousePos.x <= mX + mW - 20.f &&
            mousePos.y >= listY && mousePos.y < listY + visibleRows * rowH) {
            int rel = static_cast<int>((mousePos.y - listY) / rowH);
            int idx = adminShiftPickerScroll + rel;
            if (idx >= 0 && idx < static_cast<int>(filtered.size())) {
                selectAdminShiftById(s_cachedAdminProfiles[filtered[idx]].maCa);
                return true;
            }
        }
    }

    return true;
}

void CinemaUIApp::renderShiftReportView() {
    sf::Vector2f viewSz = window.getView().getSize();
    float viewW = viewSz.x > 0.f ? viewSz.x : 1728.f;
    float viewH = viewSz.y > 0.f ? viewSz.y : 972.f;

    syncShiftReportLayout(viewW, viewH);

    float contentAreaW = viewW - sidebarWidth;
    float contentAreaH = viewH;

    // Clean light canvas (#F1F5F9)
    sf::RectangleShape bgRect(sf::Vector2f(contentAreaW, contentAreaH));
    bgRect.setPosition(sidebarWidth, 0.f);
    bgRect.setFillColor(sf::Color(241, 245, 249));
    window.draw(bgRect);

    auto buildText = [&](const std::string& text, unsigned int baseSize, const sf::Color& color, bool bold) -> sf::Text {
        sf::Text t;
        t.setFont(bold ? Theme::FontTitle : Theme::FontPrimary);
        t.setCharacterSize(Theme::scaleFont(baseSize));
        t.setFillColor(color);
        t.setString(toSfString(text));
        return t;
    };

    auto fitTextWidth = [&](sf::Text& t, float maxWidth) -> float {
        sf::FloatRect b = t.getLocalBounds();
        float sc = 1.f;
        if (maxWidth > 0.f && b.width > maxWidth && b.width > 0.f) {
            sc = maxWidth / b.width;
            t.setScale(sc, sc);
        }
        return sc;
    };

    auto measureTxtW = [&](const std::string& text, unsigned int baseSize, bool bold = false) -> float {
        sf::Text t = buildText(text, baseSize, sf::Color::Black, bold);
        return t.getLocalBounds().width;
    };

    auto drawTxt = [&](const std::string& text, float x, float y, unsigned int baseSize, const sf::Color& color, bool bold = false, float maxWidth = 0.f) {
        sf::Text t = buildText(text, baseSize, color, bold);
        fitTextWidth(t, maxWidth);
        t.setPosition(std::round(x), std::round(y));
        window.draw(t);
    };

    auto drawRightTxt = [&](const std::string& text, float rightX, float y, unsigned int baseSize, const sf::Color& color, bool bold = false, float maxWidth = 0.f) {
        sf::Text t = buildText(text, baseSize, color, bold);
        float sc = fitTextWidth(t, maxWidth);
        sf::FloatRect b = t.getLocalBounds();
        t.setPosition(std::round(rightX - (b.width + b.left) * sc), std::round(y));
        window.draw(t);
    };

    auto drawCenteredTxt = [&](const std::string& text, float cx, float cy, unsigned int baseSize, const sf::Color& color, bool bold = false, float maxWidth = 0.f) {
        sf::Text t = buildText(text, baseSize, color, bold);
        float sc = fitTextWidth(t, maxWidth);
        sf::FloatRect b = t.getLocalBounds();
        t.setPosition(std::round(cx - (b.width * 0.5f + b.left) * sc), std::round(cy - (b.height * 0.5f + b.top) * sc));
        window.draw(t);
    };

    auto drawCard = [&](float x, float y, float w, float h, float radius = 12.f) {
        RoundedRectRenderer::render(
            window,
            sf::Vector2f(x, y),
            sf::Vector2f(w, h),
            radius,
            sf::Color::White,
            1.f,
            sf::Color(226, 232, 240)
        );
    };

    const sf::Color textDark(15, 23, 42);
    const sf::Color textBody(51, 65, 85);
    const sf::Color textMuted(71, 85, 105);
    const sf::Color accentBlue(2, 132, 199);
    const sf::Color accentGreen(21, 128, 61);
    const sf::Color accentAmber(180, 83, 9);
    const sf::Color accentRed(220, 38, 38);

    float padX = 20.f;
    float startX = sidebarWidth + padX;
    float contentW = std::max(800.f, viewW - startX - padX);

    // Clear status banner automatically after 7 seconds
    if (!shiftStatusBannerMsg.empty() && shiftStatusBannerClock.getElapsedTime().asSeconds() > 7.0f) {
        shiftStatusBannerMsg.clear();
    }

    // =========================================================================================
    // MODE A: ADMIN REVENUE RECONCILIATION & SHIFT CLOSING
    // =========================================================================================
    if ((currentUserRole == "Admin" || currentUserRole == "Khách") && !adminShowHistorySubView) {
        bool hasProfiles = !s_cachedAdminProfiles.empty();
        int totalShifts = static_cast<int>(s_cachedAdminProfiles.size());
        bool hasSelectedShift = (hasProfiles && !adminSelectedShiftId.empty() && adminSelectedShiftIdx >= 0 && adminSelectedShiftIdx < totalShifts);

        // Update "Chọn ca (N)" button label
        if (btnAdminShiftExit) {
            btnAdminShiftExit->setText("Chọn ca (" + std::to_string(totalShifts) + ")");
            bool canChooseShift = totalShifts > 0;
            if (btnAdminShiftExit->isEnabled() != canChooseShift) {
                btnAdminShiftExit->setEnabled(canChooseShift);
            }
        }

        // Helper lambda to draw Shift Picker Modal Overlay on top when open
        auto renderShiftPickerModal = [&]() {
            if (!adminShiftPickerOpen) return;

            sf::RectangleShape backdrop(sf::Vector2f(viewW, viewH));
            backdrop.setPosition(0.f, 0.f);
            backdrop.setFillColor(sf::Color(15, 23, 42, 130));
            window.draw(backdrop);

            float safeW = std::max(1100.f, viewW);
            float safeH = std::max(760.f, viewH);
            float mW = std::min(880.f, safeW - 80.f);
            float mH = std::min(580.f, safeH - 80.f);
            float mX = std::round((safeW - mW) * 0.5f);
            float mY = std::round((safeH - mH) * 0.5f);

            RoundedRectRenderer::render(window, sf::Vector2f(mX, mY), sf::Vector2f(mW, mH), 14.f, sf::Color::White, 1.f, sf::Color(203, 213, 225));

            std::string searchTxt = inputAdminShiftSearch ? inputAdminShiftSearch->getText() : "";
            std::vector<int> filtered = getFilteredAdminShiftIndices(adminShiftPickerStatusFilter, searchTxt);

            drawTxt("Chọn ca đối soát", mX + 24.f, mY + 20.f, 19, textDark, true, 240.f);
            std::string cntBadge = std::to_string(filtered.size()) + " / " + std::to_string(totalShifts) + " ca";
            float cbW = std::max(84.f, measureTxtW(cntBadge, 12, true) + 22.f);
            RoundedRectRenderer::render(window, sf::Vector2f(mX + 210.f, mY + 21.f), sf::Vector2f(cbW, 24.f), 12.f, sf::Color(240, 249, 255), 1.f, sf::Color(186, 230, 253));
            drawCenteredTxt(cntBadge, mX + 210.f + cbW * 0.5f, mY + 33.f, 12, accentBlue, true, cbW - 10.f);

            // Close [X] button
            float closeX = mX + mW - 46.f;
            float closeY = mY + 18.f;
            RoundedRectRenderer::render(window, sf::Vector2f(closeX, closeY), sf::Vector2f(30.f, 30.f), 8.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
            drawCenteredTxt("X", closeX + 15.f, closeY + 15.f, 13, textMuted, true);

            // Filter Pills: Tất cả | Đang mở | Chờ duyệt | Đã duyệt
            const char* pillLabels[4] = {"Tất cả", "Đang mở", "Chờ duyệt", "Đã duyệt"};
            float pillWidths[4] = {78.f, 94.f, 98.f, 92.f};
            float pillY = mY + 70.f;
            float pillH = 34.f;
            float pillGap = 8.f;
            float px = mX + 24.f;
            for (int i = 0; i < 4; ++i) {
                bool active = (adminShiftPickerStatusFilter == i);
                RoundedRectRenderer::render(
                    window,
                    sf::Vector2f(px, pillY),
                    sf::Vector2f(pillWidths[i], pillH),
                    8.f,
                    active ? sf::Color(2, 132, 199) : sf::Color(248, 250, 252),
                    1.f,
                    active ? sf::Color(2, 132, 199) : sf::Color(203, 213, 225)
                );
                drawCenteredTxt(pillLabels[i], px + pillWidths[i] * 0.5f, pillY + pillH * 0.5f, 13, active ? sf::Color::White : textBody, true, pillWidths[i] - 10.f);
                px += pillWidths[i] + pillGap;
            }

            if (inputAdminShiftSearch) inputAdminShiftSearch->draw(window);

            // Table Header
            float thY = mY + 120.f;
            float thH = 34.f;
            sf::RectangleShape mthBg(sf::Vector2f(mW - 40.f, thH));
            mthBg.setPosition(mX + 20.f, thY);
            mthBg.setFillColor(sf::Color(248, 250, 252));
            window.draw(mthBg);
            sf::RectangleShape mthBot(sf::Vector2f(mW - 40.f, 1.f));
            mthBot.setPosition(mX + 20.f, thY + thH);
            mthBot.setFillColor(sf::Color(226, 232, 240));
            window.draw(mthBot);

            float col0 = mX + 32.f;                         // Mã ca
            float col1 = mX + 112.f;                        // Ca / Ngày giờ
            float col2 = mX + std::round(mW * 0.36f);       // Thu ngân
            float col3R = mX + std::round(mW * 0.67f);      // Doanh thu
            float col4R = mX + std::round(mW * 0.83f);      // Chênh lệch
            float col5C = mX + std::round(mW * 0.915f);     // Trạng thái

            drawTxt("MÃ CA", col0, thY + 9.f, 11, textMuted, true, 72.f);
            drawTxt("CA / NGÀY GIỜ", col1, thY + 9.f, 11, textMuted, true, mW * 0.22f);
            drawTxt("THU NGÂN", col2, thY + 9.f, 11, textMuted, true, mW * 0.20f);
            drawRightTxt("DOANH THU", col3R, thY + 9.f, 11, textMuted, true, 120.f);
            drawRightTxt("CHÊNH LỆCH", col4R, thY + 9.f, 11, textMuted, true, 120.f);
            drawCenteredTxt("TRẠNG THÁI", col5C, thY + 17.f, 11, textMuted, true, 96.f);

            float listY = thY + thH;
            float rowH = 54.f;
            float listH = std::max(160.f, mH - 180.f);
            int visibleRows = std::max(1, static_cast<int>(listH / rowH));

            if (filtered.empty()) {
                drawCenteredTxt("Không tìm thấy ca phù hợp", mX + mW * 0.5f, listY + listH * 0.42f, 16, textDark, true, mW - 80.f);
                drawCenteredTxt("Thử đổi bộ lọc trạng thái hoặc từ khóa tìm kiếm.", mX + mW * 0.5f, listY + listH * 0.54f, 13, textMuted, false, mW - 80.f);
            } else {
                int startI = std::max(0, adminShiftPickerScroll);
                int endI = std::min(static_cast<int>(filtered.size()), startI + visibleRows);
                for (int i = startI; i < endI; ++i) {
                    const auto& sp = s_cachedAdminProfiles[filtered[i]];
                    float ry = listY + static_cast<float>(i - startI) * rowH;
                    bool isSel = (!adminSelectedShiftId.empty() && sp.maCa == adminSelectedShiftId);
                    bool isHov = (i == adminShiftPickerHoveredIdx);

                    if (isSel || isHov) {
                        RoundedRectRenderer::render(
                            window,
                            sf::Vector2f(mX + 20.f, ry + 2.f),
                            sf::Vector2f(mW - 40.f, rowH - 4.f),
                            8.f,
                            isSel ? sf::Color(240, 249, 255) : sf::Color(248, 250, 252),
                            isSel ? 1.2f : 0.f,
                            isSel ? sf::Color(125, 211, 252) : sf::Color::Transparent
                        );
                    }

                    sf::RectangleShape rDiv(sf::Vector2f(mW - 48.f, 1.f));
                    rDiv.setPosition(mX + 24.f, ry + rowH - 1.f);
                    rDiv.setFillColor(sf::Color(241, 245, 249));
                    window.draw(rDiv);

                    drawTxt(sp.maCa, col0, ry + 16.f, 14, accentBlue, true, 72.f);
                    drawTxt(sp.tenCa + " • " + sp.ngay, col1, ry + 9.f, 13, textDark, true, col2 - col1 - 12.f);
                    drawTxt(sp.khungGio, col1, ry + 29.f, 12, textMuted, false, col2 - col1 - 12.f);
                    drawTxt(sp.thuNgan, col2, ry + 16.f, 13, textDark, false, col3R - col2 - 110.f);
                    drawRightTxt(formatDongShort(sp.tongDoanhThu), col3R, ry + 16.f, 13, textDark, true, 120.f);

                    std::string diffStr = formatSignedDiffVnd(sp.chenhLech);
                    sf::Color diffCol = (sp.chenhLech == 0) ? accentGreen : (sp.chenhLech > 0 ? accentAmber : accentRed);
                    drawRightTxt(diffStr, col4R, ry + 16.f, 13, diffCol, true, 120.f);

                    sf::Color sBg, sBr, sFg, sDot;
                    getShiftStatusColors(sp.trangThai, sBg, sBr, sFg, sDot);
                    std::string sLbl = getShiftStatusLabel(sp.trangThai);
                    float spW = std::min(96.f, mW * 0.12f);
                    RoundedRectRenderer::render(window, sf::Vector2f(col5C - spW * 0.5f, ry + 14.f), sf::Vector2f(spW, 26.f), 13.f, sBg, 1.f, sBr);
                    drawCenteredTxt(sLbl, col5C, ry + 27.f, 12, sFg, true, spW - 10.f);
                }

                if (static_cast<int>(filtered.size()) > visibleRows) {
                    drawRightTxt("Cuộn chuột để xem thêm (" + std::to_string(startI + 1) + "-" + std::to_string(endI) + "/" + std::to_string(filtered.size()) + ")", mX + mW - 24.f, mY + mH - 22.f, 11, textMuted, false, 240.f);
                }
            }
        };

        // -----------------------------------------------------------------
        // 1. UNIFIED HEADER: THÔNG TIN CA & TRẠNG THÁI (y = 16, h = 84)
        // -----------------------------------------------------------------
        float hdrY = 16.f;
        float hdrH = 84.f;
        drawCard(startX, hdrY, contentW, hdrH, 12.f);

        float rightBtnsReserve = 400.f;
        float hdrTextMaxW = std::max(360.f, contentW - rightBtnsReserve - 36.f);

        std::string hdrSubText;
        if (!hasSelectedShift) {
            if (shiftDataLoading) hdrSubText = "Đang tải dữ liệu ca trực...";
            else if (!shiftLoadError.empty()) hdrSubText = shiftLoadError;
            else if (!hasProfiles) hdrSubText = "Chưa có dữ liệu ca trực trong hệ thống.";
        }

        bool hasHdrSubLine = hasSelectedShift || !hdrSubText.empty();
        float titleY = hasHdrSubLine ? (hdrY + 12.f) : std::round(hdrY + (hdrH - 26.f) * 0.5f);
        drawTxt("Báo cáo kết ca & Đối soát", startX + 22.f, titleY, 20, textDark, true, std::min(340.f, hdrTextMaxW));

        if (hasSelectedShift) {
            const auto& p = s_cachedAdminProfiles[adminSelectedShiftIdx];
            adminShiftApproved = (p.trangThai == "DaDuyet");

            // Status Pill right beside title
            float titleW = std::min(340.f, measureTxtW("Báo cáo kết ca & Đối soát", 20, true));
            float pillX = startX + 22.f + titleW + 16.f;
            sf::Color sBg, sBr, sFg, sDot;
            getShiftStatusColors(p.trangThai, sBg, sBr, sFg, sDot);
            std::string statusLabel = getShiftStatusLabel(p.trangThai);
            float pillW = std::max(114.f, measureTxtW(statusLabel, 13, true) + 38.f);

            RoundedRectRenderer::render(window, sf::Vector2f(pillX, hdrY + 14.f), sf::Vector2f(pillW, 28.f), 14.f, sBg, 1.f, sBr);
            sf::CircleShape dot(4.f);
            dot.setFillColor(sDot);
            dot.setPosition(pillX + 12.f, hdrY + 24.f);
            window.draw(dot);
            drawTxt(statusLabel, pillX + 26.f, hdrY + 17.f, 13, sFg, true, pillW - 34.f);

            // Concise shift metadata strip on line 2
            std::string metaLine = p.maCa + "  •  " + p.tenCa + " (" + p.quay + ")  •  Thu ngân: " + p.thuNgan + "  •  " + p.khungGio + "  •  " + p.ngay;
            drawTxt(metaLine, startX + 22.f, hdrY + 48.f, 14, textMuted, false, hdrTextMaxW);
        } else if (!hdrSubText.empty()) {
            drawTxt(hdrSubText, startX + 22.f, hdrY + 48.f, 14, shiftLoadError.empty() ? textMuted : accentRed, false, hdrTextMaxW);
        }

        if (btnAdminShiftExit) btnAdminShiftExit->draw(window);
        if (btnAdminShiftHistory) btnAdminShiftHistory->draw(window);
        if (btnAdminShiftRefresh) btnAdminShiftRefresh->draw(window);

        // Handle Loading / Error / Empty / Unselected Waiting State cleanly
        if (shiftDataLoading || !shiftLoadError.empty() || !hasProfiles || !hasSelectedShift) {
            float stY = hdrY + hdrH + 20.f;
            float stH = 260.f;
            drawCard(startX, stY, contentW, stH, 12.f);
            if (shiftDataLoading) {
                drawCenteredTxt("Đang tải báo cáo kết ca...", startX + contentW * 0.5f, stY + 110.f, 19, accentBlue, true, contentW - 80.f);
                drawCenteredTxt("Vui lòng chờ trong giây lát.", startX + contentW * 0.5f, stY + 152.f, 14, textMuted, false, contentW - 80.f);
            } else if (!shiftLoadError.empty()) {
                drawCenteredTxt("Không thể tải dữ liệu đối soát", startX + contentW * 0.5f, stY + 104.f, 19, accentRed, true, contentW - 80.f);
                drawCenteredTxt(shiftLoadError, startX + contentW * 0.5f, stY + 144.f, 14, textBody, false, contentW - 80.f);
                drawCenteredTxt("Nhấn 'Làm mới' ở góc trên để thử lại.", startX + contentW * 0.5f, stY + 178.f, 13, textMuted, false, contentW - 80.f);
            } else if (!hasProfiles) {
                drawCenteredTxt("Chưa có dữ liệu ca trực", startX + contentW * 0.5f, stY + 108.f, 19, textDark, true, contentW - 80.f);
                drawCenteredTxt("Khi nhân viên mở hoặc chốt ca, báo cáo đối soát doanh thu sẽ hiển thị tại đây.", startX + contentW * 0.5f, stY + 148.f, 14, textMuted, false, contentW - 80.f);
            } else {
                // Waiting state when no shift is selected yet
                drawCenteredTxt("Chưa chọn ca trực để đối soát", startX + contentW * 0.5f, stY + 86.f, 20, textDark, true, contentW - 80.f);
                drawCenteredTxt("Mở danh sách ca để lọc theo trạng thái, tìm theo mã ca hoặc thu ngân và xem chi tiết đối soát.", startX + contentW * 0.5f, stY + 126.f, 14, textMuted, false, contentW - 80.f);
                if (btnAdminOpenShiftPicker) {
                    btnAdminOpenShiftPicker->setText("Mở danh sách ca (" + std::to_string(totalShifts) + ")");
                    btnAdminOpenShiftPicker->draw(window);
                }
            }
            renderShiftPickerModal();
            return;
        }

        const auto& p = s_cachedAdminProfiles[adminSelectedShiftIdx];

        // -----------------------------------------------------------------
        // 2. KPI SUMMARY CARDS: TỔNG, VÉ, F&B, VOUCHER (y = 114, h = 126)
        // -----------------------------------------------------------------
        float kpiY = 114.f;
        float kpiH = 126.f;
        float kpiGap = 14.f;
        float kpiW = (contentW - 3.f * kpiGap) / 4.f;

        auto drawKpiCard = [&](int idx, const std::string& label, const std::string& value, const std::string& sub,
                               const sf::Color& accent, const sf::Color& valCol) {
            float cx = startX + static_cast<float>(idx) * (kpiW + kpiGap);
            drawCard(cx, kpiY, kpiW, kpiH, 12.f);

            // Clean top accent stripe
            RoundedRectRenderer::render(window, sf::Vector2f(cx + 18.f, kpiY + 16.f), sf::Vector2f(4.f, 20.f), 2.f, accent);
            drawTxt(label, cx + 30.f, kpiY + 14.f, 13, textMuted, true, kpiW - 48.f);

            drawTxt(value, cx + 18.f, kpiY + 46.f, 24, valCol, true, kpiW - 36.f);
            drawTxt(sub, cx + 18.f, kpiY + 90.f, 13, textMuted, false, kpiW - 36.f);
        };

        // Card 1: Tổng doanh thu ca
        std::string gdSub = (p.tongLuotGD > 0)
            ? (std::to_string(p.tongLuotGD) + " giao dịch  •  Thực tế " + formatDongShort(p.tienThucTe))
            : ("Thực tế: " + formatDongShort(p.tienThucTe));
        std::string totalRevenueLabel = p.coDuLieuNguon
            ? formatDongShort(p.tongDoanhThu)
            : "Chưa đối soát";
        drawKpiCard(0, "TỔNG DOANH THU", totalRevenueLabel, gdSub, sf::Color(15, 23, 42), textDark);

        // Card 2: Doanh thu vé
        std::string tkSub = std::to_string(p.tongSoVe) + " vé";
        if (p.tongSoVe > 0) {
            std::string parts;
            if (p.veVip > 0) parts += "VIP " + std::to_string(p.veVip);
            if (p.veThuong > 0) parts += (parts.empty() ? "" : " • ") + std::string("Thường ") + std::to_string(p.veThuong);
            if (p.veSweetbox > 0) parts += (parts.empty() ? "" : " • ") + std::string("Đôi ") + std::to_string(p.veSweetbox);
            if (!parts.empty()) tkSub += "  (" + parts + ")";
        } else if (p.doanhThuVe > 0) {
            tkSub = "Tổng hợp doanh thu ca";
        }
        drawKpiCard(1, "DOANH THU VÉ", formatDongShort(p.doanhThuVe), tkSub, accentBlue, accentBlue);

        // Card 3: Doanh thu F&B (share of gross pre-discount sales)
        std::string fnbSub;
        if (p.doanhThuFnb > 0 || p.soComboMonLe > 0) {
            long long grossBase = (p.doanhThuVe + p.doanhThuFnb > 0) ? (p.doanhThuVe + p.doanhThuFnb) : p.tongDoanhThu;
            double pct = (grossBase > 0) ? (p.doanhThuFnb * 100.0 / grossBase) : 0.0;
            char pctBuf[32];
            std::snprintf(pctBuf, sizeof(pctBuf), "%.1f%% tổng gốc", pct);
            fnbSub = std::to_string(p.soComboMonLe) + " món  •  " + pctBuf;
        } else {
            fnbSub = "Chưa phát sinh F&B";
        }
        drawKpiCard(2, "DOANH THU F&B", formatDongShort(p.doanhThuFnb), fnbSub, sf::Color(217, 119, 6), accentAmber);

        // Card 4: Voucher / Giảm giá (separate deductions: voucher + redeemed points; NEVER revenue)
        long long totalDeduction = p.voucherGiamGia + p.tienGiamDiemTong;
        std::string vcVal = p.voucherDataVerified
            ? ((totalDeduction > 0) ? ("-" + formatDongShort(totalDeduction)) : "0 đ")
            : "Chưa xác minh";
        std::string vcSub = p.voucherDataVerified
            ? ((p.soLuotVoucher > 0) ? (std::to_string(p.soLuotVoucher) + " lượt áp dụng") : "Không áp dụng")
            : "Thiếu liên kết voucher trên hóa đơn";
        if (p.voucherDataVerified && p.tienGiamDiemTong > 0) {
            if (p.voucherGiamGia > 0) {
                vcSub = "Voucher -" + formatDongShort(p.voucherGiamGia) + " • Điểm -" + formatDongShort(p.tienGiamDiemTong);
            } else {
                vcSub = "Quy đổi " + std::to_string(p.soDiemQuyDoiTong) + " điểm";
            }
        } else if (p.voucherDataVerified && p.vouchers.size() == 1) {
            const auto& v = p.vouchers[0];
            vcSub = v.tenKhuyenMai;
            if (!v.maCode.empty()) vcSub += " [" + v.maCode + "]";
        } else if (p.voucherDataVerified && p.vouchers.size() > 1) {
            vcSub = std::to_string(p.vouchers.size()) + " voucher";
        }
        drawKpiCard(3, "VOUCHER / GIẢM GIÁ", vcVal, vcSub, sf::Color(225, 29, 72), totalDeduction > 0 ? accentRed : textMuted);

        // -----------------------------------------------------------------
        // 3. MAIN 2-COLUMN BODY (y = 254 .. viewH - 16)
        // -----------------------------------------------------------------
        float bodyY = 254.f;
        float bodyH = std::max(500.f, viewH - bodyY - 16.f);
        float colGap = 16.f;
        float leftW = std::round((contentW - colGap) * 0.575f);
        float rightX = startX + leftW + colGap;
        float rightW = contentW - leftW - colGap;

        float payCardH = std::round(bodyH * 0.565f);
        float handCardY = bodyY + payCardH + 14.f;
        float handCardH = std::max(210.f, bodyH - payCardH - 14.f);

        // =================================================================
        // 3.1 LEFT TOP: BẢNG ĐỐI SOÁT PHƯƠNG THỨC THANH TOÁN (4 clean cols)
        // =================================================================
        drawCard(startX, bodyY, leftW, payCardH, 12.f);

        drawTxt("Đối soát phương thức thanh toán", startX + 20.f, bodyY + 16.f, 17, textDark, true, leftW - 220.f);

        bool isBalanced = (p.chenhLech == 0);
        std::string balStr = isBalanced
            ? "Khớp 100%"
            : (std::string(p.chenhLech > 0 ? "Dư +" : "Thiếu ") + formatDongShort(p.chenhLech));
        float balW = std::max(116.f, measureTxtW(balStr, 13, true) + 28.f);
        sf::Color balBg = isBalanced ? sf::Color(220, 252, 231) : (p.chenhLech > 0 ? sf::Color(254, 243, 199) : sf::Color(254, 226, 226));
        sf::Color balBr = isBalanced ? sf::Color(134, 239, 172) : (p.chenhLech > 0 ? sf::Color(252, 211, 77) : sf::Color(252, 165, 165));
        sf::Color balFg = isBalanced ? accentGreen : (p.chenhLech > 0 ? accentAmber : accentRed);
        RoundedRectRenderer::render(window, sf::Vector2f(startX + leftW - 20.f - balW, bodyY + 14.f), sf::Vector2f(balW, 28.f), 14.f, balBg, 1.f, balBr);
        drawCenteredTxt(balStr, startX + leftW - 20.f - balW * 0.5f, bodyY + 28.f, 13, balFg, true, balW - 14.f);

        // Table Header Bar
        float thY = bodyY + 54.f;
        float thH = 38.f;
        sf::RectangleShape thBg(sf::Vector2f(leftW - 2.f, thH));
        thBg.setPosition(startX + 1.f, thY);
        thBg.setFillColor(sf::Color(248, 250, 252));
        window.draw(thBg);

        sf::RectangleShape thTop(sf::Vector2f(leftW - 2.f, 1.f));
        thTop.setPosition(startX + 1.f, thY);
        thTop.setFillColor(sf::Color(226, 232, 240));
        window.draw(thTop);

        sf::RectangleShape thBot(sf::Vector2f(leftW - 2.f, 1.f));
        thBot.setPosition(startX + 1.f, thY + thH);
        thBot.setFillColor(sf::Color(226, 232, 240));
        window.draw(thBot);

        // 4 Clean Columns: Phương thức | Hệ thống | Thực tế | Chênh lệch
        float cMethodX = startX + 20.f;
        float cSysR = startX + std::round(leftW * 0.56f);
        float cActR = startX + std::round(leftW * 0.78f);
        float cDiffC = startX + std::round(leftW * 0.90f);

        drawTxt("PHƯƠNG THỨC", cMethodX, thY + 10.f, 12, textMuted, true, leftW * 0.32f);
        drawRightTxt("HỆ THỐNG", cSysR, thY + 10.f, 12, textMuted, true, leftW * 0.20f);
        drawRightTxt("THỰC TẾ", cActR, thY + 10.f, 12, textMuted, true, leftW * 0.20f);
        drawCenteredTxt("CHÊNH LỆCH", cDiffC, thY + 19.f, 12, textMuted, true, leftW * 0.18f);

        struct PayRow {
            std::string name;
            std::string sub;
            long long sysAmt;
            long long actAmt;
            int icon;
        };
        std::vector<PayRow> payRows = {
            {"Tiền mặt", "", p.tienMatHT, p.tienMatThucTe, 0},
            {"Quét mã QR", p.soGdQR > 0 ? (std::to_string(p.soGdQR) + " giao dịch") : "", p.quetQrHT, p.quetQrThucTe, 1},
            {"Thẻ POS", p.soGdCard > 0 ? (std::to_string(p.soGdCard) + " giao dịch") : "", p.caThePosHT, p.caThePosThucTe, 2}
        };

        float footerH = 62.f;
        float availRowsH = std::max(168.f, payCardH - (thY - bodyY + thH) - footerH - 8.f);
        float rowH = std::min(76.f, availRowsH / 3.f);
        float rowStartY = thY + thH;

        for (size_t i = 0; i < payRows.size(); ++i) {
            float ry = rowStartY + static_cast<float>(i) * rowH;
            const auto& pr = payRows[i];

            // Row divider
            sf::RectangleShape div(sf::Vector2f(leftW - 40.f, 1.f));
            div.setPosition(startX + 20.f, ry + rowH);
            div.setFillColor(sf::Color(241, 245, 249));
            window.draw(div);

            // Clean icon badge
            float icY = ry + (rowH - 34.f) * 0.5f;
            if (pr.icon == 0) {
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX, icY), sf::Vector2f(34.f, 34.f), 8.f, sf::Color(220, 252, 231));
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX + 8.f, icY + 11.f), sf::Vector2f(18.f, 12.f), 2.f, sf::Color::White, 1.4f, accentGreen);
                sf::CircleShape d(2.2f);
                d.setFillColor(accentGreen);
                d.setPosition(cMethodX + 14.8f, icY + 14.8f);
                window.draw(d);
            } else if (pr.icon == 1) {
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX, icY), sf::Vector2f(34.f, 34.f), 8.f, sf::Color(224, 242, 254));
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX + 9.f, icY + 9.f), sf::Vector2f(6.f, 6.f), 1.f, accentBlue);
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX + 19.f, icY + 9.f), sf::Vector2f(6.f, 6.f), 1.f, accentBlue);
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX + 9.f, icY + 19.f), sf::Vector2f(6.f, 6.f), 1.f, accentBlue);
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX + 19.f, icY + 19.f), sf::Vector2f(6.f, 6.f), 1.f, accentBlue);
            } else {
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX, icY), sf::Vector2f(34.f, 34.f), 8.f, sf::Color(238, 242, 255));
                RoundedRectRenderer::render(window, sf::Vector2f(cMethodX + 8.f, icY + 10.f), sf::Vector2f(18.f, 14.f), 2.f, sf::Color::White, 1.4f, sf::Color(79, 70, 229));
                sf::RectangleShape st(sf::Vector2f(18.f, 3.f));
                st.setPosition(cMethodX + 8.f, icY + 13.f);
                st.setFillColor(sf::Color(79, 70, 229));
                window.draw(st);
            }

            if (pr.sub.empty()) {
                drawTxt(pr.name, cMethodX + 46.f, ry + rowH * 0.5f - 10.f, 15, textDark, true, leftW * 0.30f);
            } else {
                drawTxt(pr.name, cMethodX + 46.f, ry + rowH * 0.5f - 19.f, 15, textDark, true, leftW * 0.30f);
                drawTxt(pr.sub, cMethodX + 46.f, ry + rowH * 0.5f + 4.f, 12, textMuted, false, leftW * 0.30f);
            }

            drawRightTxt(formatDongShort(pr.sysAmt), cSysR, ry + rowH * 0.5f - 10.f, 15, textDark, true, leftW * 0.20f);
            drawRightTxt(formatDongShort(pr.actAmt), cActR, ry + rowH * 0.5f - 10.f, 15, textDark, true, leftW * 0.20f);

            long long rowDiff = pr.actAmt - pr.sysAmt;
            sf::Color pBg = (rowDiff == 0) ? sf::Color(220, 252, 231) : (rowDiff > 0 ? sf::Color(254, 243, 199) : sf::Color(254, 226, 226));
            sf::Color pBr = (rowDiff == 0) ? sf::Color(134, 239, 172) : (rowDiff > 0 ? sf::Color(252, 211, 77) : sf::Color(252, 165, 165));
            sf::Color pFg = (rowDiff == 0) ? accentGreen : (rowDiff > 0 ? accentAmber : accentRed);
            std::string dStr = (rowDiff == 0) ? "0 đ" : ((rowDiff > 0 ? "+" : "") + formatDongShort(rowDiff));
            float pillW = std::min(leftW * 0.18f, std::max(76.f, measureTxtW(dStr, 13, true) + 22.f));
            RoundedRectRenderer::render(window, sf::Vector2f(cDiffC - pillW * 0.5f, ry + (rowH - 28.f) * 0.5f), sf::Vector2f(pillW, 28.f), 14.f, pBg, 1.f, pBr);
            drawCenteredTxt(dStr, cDiffC, ry + rowH * 0.5f, 13, pFg, true, pillW - 12.f);
        }

        // Total Footer Row
        float tfY = bodyY + payCardH - footerH;
        RoundedRectRenderer::render(window, sf::Vector2f(startX + 4.f, tfY), sf::Vector2f(leftW - 8.f, footerH - 4.f), 8.f, sf::Color(248, 250, 252));
        drawTxt("Tổng cộng", cMethodX, tfY + 18.f, 16, textDark, true, leftW * 0.30f);
        drawRightTxt(formatDongShort(p.tongDoanhThu), cSysR, tfY + 18.f, 16, accentBlue, true, leftW * 0.21f);
        drawRightTxt(formatDongShort(p.tienThucTe), cActR, tfY + 18.f, 16, accentBlue, true, leftW * 0.21f);
        std::string totDiffStr = (p.chenhLech == 0) ? "Khớp 0 đ" : ((p.chenhLech > 0 ? "+" : "") + formatDongShort(p.chenhLech));
        drawCenteredTxt(totDiffStr, cDiffC, tfY + 29.f, 14, isBalanced ? accentGreen : accentRed, true, leftW * 0.18f);

        // =================================================================
        // 3.2 LEFT BOTTOM: BÀN GIAO & PHÊ DUYỆT CA
        // =================================================================
        drawCard(startX, handCardY, leftW, handCardH, 12.f);

        drawTxt("Bàn giao & Phê duyệt ca", startX + 20.f, handCardY + 16.f, 17, textDark, true, leftW * 0.55f);

        // Show concise context hint on top right of Handover card only when relevant
        std::string rightHint;
        sf::Color hintColor = textMuted;
        if (p.trangThai == "DaDuyet") {
            rightHint = !p.thoiGianDuyet.empty() ? ("Đã duyệt • " + p.thoiGianDuyet) : "Ca đã được duyệt";
            hintColor = accentGreen;
        } else if (currentUserRole != "Admin") {
            rightHint = "Chỉ Admin được duyệt ca";
            hintColor = accentAmber;
        } else if (p.daKhoa) {
            rightHint = "Đã khóa bàn giao • Chờ duyệt";
            hintColor = accentBlue;
        } else if (p.trangThai == "DangLam") {
            rightHint = "Chờ thu ngân chốt ca";
            hintColor = accentAmber;
        }
        if (!rightHint.empty()) {
            drawRightTxt(rightHint, startX + leftW - 20.f, handCardY + 19.f, 13, hintColor, true, leftW * 0.42f);
        }

        float innerX = startX + 20.f;
        float innerW = leftW - 40.f;
        float fieldGap = 16.f;
        float fieldW = (innerW - fieldGap) * 0.5f;

        drawTxt("Nhân viên nhận ca", innerX, handCardY + 58.f, 13, textBody, true, fieldW);
        drawTxt("Mã PIN quản lý", innerX + fieldW + fieldGap, handCardY + 58.f, 13, textBody, true, fieldW);

        // Update interactive enablement based on shift status & role
        bool isAdmin = (currentUserRole == "Admin");
        bool canHandover = (!shiftActionInProgress && p.trangThai != "DaDuyet" && p.trangThai != "DangLam" && !p.daKhoa);
        bool canApprove = (!shiftActionInProgress && isAdmin && (p.trangThai == "ChoDuyet" || p.trangThai == "YeuCauDieuChinh"));
        bool canReject = (!shiftActionInProgress && isAdmin && p.trangThai == "ChoDuyet");

        if (btnAdminCashierHandover && btnAdminCashierHandover->isEnabled() != canHandover) {
            btnAdminCashierHandover->setEnabled(canHandover);
        }
        if (btnAdminManagerApprove && btnAdminManagerApprove->isEnabled() != canApprove) {
            btnAdminManagerApprove->setEnabled(canApprove);
        }
        if (btnAdminManagerReject && btnAdminManagerReject->isEnabled() != canReject) {
            btnAdminManagerReject->setEnabled(canReject);
        }

        if (adminNextCashierDropdown) adminNextCashierDropdown->draw(window);
        if (inputAdminManagerPin) inputAdminManagerPin->draw(window);

        // Inline operation feedback / validation banner (shown only when non-empty)
        float bannerY = handCardY + 142.f;
        if (!shiftStatusBannerMsg.empty()) {
            sf::Color bBg = shiftStatusBannerIsError ? sf::Color(254, 242, 242) : sf::Color(240, 253, 244);
            sf::Color bBr = shiftStatusBannerIsError ? sf::Color(252, 165, 165) : sf::Color(134, 239, 172);
            sf::Color bFg = shiftStatusBannerIsError ? accentRed : accentGreen;
            RoundedRectRenderer::render(window, sf::Vector2f(innerX, bannerY), sf::Vector2f(innerW, 34.f), 8.f, bBg, 1.f, bBr);
            drawTxt(shiftStatusBannerMsg, innerX + 14.f, bannerY + 7.f, 13, bFg, true, innerW - 28.f);
        } else if (p.coDuLieuNguon && p.doanhThuNguon != p.tongDoanhThu) {
            RoundedRectRenderer::render(window, sf::Vector2f(innerX, bannerY), sf::Vector2f(innerW, 34.f), 8.f, sf::Color(254, 226, 226), 1.f, sf::Color(252, 165, 165));
            drawTxt("Cần xác nhận: doanh thu ca " + formatDongShort(p.tongDoanhThu) +
                    ", hóa đơn nguồn " + formatDongShort(p.doanhThuNguon) +
                    " (mã ca hóa đơn có thể chưa được gán).",
                    innerX + 14.f, bannerY + 7.f, 13, accentRed, false, innerW - 28.f);
        } else if (!p.coDuLieuNguon) {
            RoundedRectRenderer::render(window, sf::Vector2f(innerX, bannerY), sf::Vector2f(innerW, 34.f), 8.f, sf::Color(254, 243, 199), 1.f, sf::Color(252, 211, 77));
            drawTxt("Không có hóa đơn nào gắn mã ca này; doanh thu chưa thể đối soát.",
                    innerX + 14.f, bannerY + 7.f, 13, accentAmber, false, innerW - 28.f);
        } else if (p.chenhLech != 0 && p.trangThai != "DaDuyet") {
            RoundedRectRenderer::render(window, sf::Vector2f(innerX, bannerY), sf::Vector2f(innerW, 34.f), 8.f, sf::Color(255, 251, 235), 1.f, sf::Color(253, 230, 138));
            drawTxt("Lưu ý: Ca có chênh lệch " + formatDongShort(p.chenhLech) + ", cần kiểm tra trước khi duyệt.", innerX + 14.f, bannerY + 7.f, 13, accentAmber, false, innerW - 28.f);
        }

        if (btnAdminCashierHandover) btnAdminCashierHandover->draw(window);
        if (btnAdminManagerApprove) btnAdminManagerApprove->draw(window);
        if (btnAdminManagerReject) btnAdminManagerReject->draw(window);

        // =================================================================
        // 3.3 RIGHT FULL-HEIGHT CARD: DOANH THU THEO SUẤT CHIẾU & F&B
        // =================================================================
        drawCard(rightX, bodyY, rightW, bodyH, 12.f);

        // --- Top Section: Doanh thu theo suất chiếu ---
        drawTxt("Doanh thu theo suất chiếu", rightX + 20.f, bodyY + 16.f, 17, textDark, true, rightW - 130.f);
        if (!p.mvStats.empty()) {
            drawRightTxt(std::to_string(p.mvStats.size()) + " phim", rightX + rightW - 20.f, bodyY + 19.f, 13, textMuted, true, 90.f);
        }

        float fnbSectionH = std::max(210.f, std::round(bodyH * 0.34f));
        float mvAreaBottom = bodyY + bodyH - fnbSectionH - 12.f;
        float mvY = bodyY + 54.f;
        float mvRowH = 62.f;
        float mvGap = 10.f;

        if (p.mvStats.empty()) {
            RoundedRectRenderer::render(window, sf::Vector2f(rightX + 20.f, mvY), sf::Vector2f(rightW - 40.f, 84.f), 10.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
            drawCenteredTxt(
                p.doanhThuVe > 0 ? ("Tổng doanh thu vé: " + formatDongShort(p.doanhThuVe)) : "Chưa có giao dịch vé trong ca",
                rightX + rightW * 0.5f,
                mvY + 32.f,
                15,
                textDark,
                true,
                rightW - 64.f
            );
            drawCenteredTxt(
                p.doanhThuVe > 0 ? "Không có chi tiết vé theo từng suất chiếu." : "Dữ liệu suất chiếu sẽ cập nhật khi phát sinh bán vé.",
                rightX + rightW * 0.5f,
                mvY + 58.f,
                13,
                textMuted,
                false,
                rightW - 64.f
            );
        } else {
            int maxMovies = std::max(1, static_cast<int>((mvAreaBottom - mvY - 22.f) / (mvRowH + mvGap)));
            size_t displayCount = std::min(p.mvStats.size(), static_cast<size_t>(maxMovies));
            for (size_t i = 0; i < displayCount; ++i) {
                float my = mvY + static_cast<float>(i) * (mvRowH + mvGap);
                RoundedRectRenderer::render(window, sf::Vector2f(rightX + 20.f, my), sf::Vector2f(rightW - 40.f, mvRowH), 10.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));

                float titleMaxW = rightW - 210.f;
                drawTxt(p.mvStats[i].title, rightX + 34.f, my + 8.f, 15, textDark, true, titleMaxW);
                drawTxt(p.mvStats[i].detail, rightX + 34.f, my + 34.f, 13, textMuted, false, titleMaxW);

                drawRightTxt(p.mvStats[i].revenue, rightX + rightW - 34.f, my + 8.f, 15, textDark, true, 150.f);
                drawRightTxt(p.mvStats[i].share, rightX + rightW - 34.f, my + 34.f, 13, p.mvStats[i].highlightShare ? accentGreen : textMuted, p.mvStats[i].highlightShare, 150.f);
            }
            if (p.mvStats.size() > displayCount) {
                float moreY = mvY + static_cast<float>(displayCount) * (mvRowH + mvGap);
                drawTxt("+" + std::to_string(p.mvStats.size() - displayCount) + " phim khác trong ca", rightX + 24.f, moreY, 13, textMuted, false, rightW - 48.f);
            }
        }

        // --- Divider & Bottom Section: Thống kê F&B ---
        float fnbTopY = bodyY + bodyH - fnbSectionH;
        sf::RectangleShape secDiv(sf::Vector2f(rightW - 40.f, 1.f));
        secDiv.setPosition(rightX + 20.f, fnbTopY);
        secDiv.setFillColor(sf::Color(226, 232, 240));
        window.draw(secDiv);

        drawTxt("Bắp nước (F&B)", rightX + 20.f, fnbTopY + 14.f, 17, textDark, true, rightW * 0.50f);
        if (p.soComboMonLe > 0 || p.doanhThuFnb > 0) {
            drawRightTxt(std::to_string(p.soComboMonLe) + " phần  •  " + formatDongShort(p.doanhThuFnb), rightX + rightW - 20.f, fnbTopY + 17.f, 13, accentAmber, true, rightW * 0.46f);
        }

        float fListY = fnbTopY + 52.f;
        if (p.topFnbs.empty()) {
            RoundedRectRenderer::render(window, sf::Vector2f(rightX + 20.f, fListY), sf::Vector2f(rightW - 40.f, 74.f), 10.f, sf::Color(248, 250, 252), 1.f, sf::Color(226, 232, 240));
            drawCenteredTxt("Chưa phát sinh giao dịch F&B trong ca", rightX + rightW * 0.5f, fListY + 37.f, 14, textMuted, false, rightW - 64.f);
        } else {
            float fRowH = 42.f;
            float fRowGap = 8.f;
            int maxFnbs = std::max(1, static_cast<int>((bodyY + bodyH - fListY - 14.f) / (fRowH + fRowGap)));
            size_t showFnbs = std::min(p.topFnbs.size(), static_cast<size_t>(maxFnbs));
            for (size_t i = 0; i < showFnbs; ++i) {
                float fy = fListY + static_cast<float>(i) * (fRowH + fRowGap);
                RoundedRectRenderer::render(window, sf::Vector2f(rightX + 20.f, fy), sf::Vector2f(rightW - 40.f, fRowH), 8.f, sf::Color(255, 251, 235), 1.f, sf::Color(253, 230, 138));
                drawTxt(p.topFnbs[i].name, rightX + 34.f, fy + 10.f, 14, textDark, true, rightW - 190.f);
                drawRightTxt(p.topFnbs[i].qty, rightX + rightW - 34.f, fy + 10.f, 14, accentAmber, true, 120.f);
            }
        }

        renderShiftPickerModal();
        return;
    }

    // =========================================================================================
    // MODE B: STAFF SHIFT AUDIT & ADMIN HISTORY SUBVIEW
    // =========================================================================================
    std::string activeCashier = !currentUserName.empty() ? currentUserName : currentUserId;
    for (const auto& u : staffUserList) {
        if (u.maNguoiDung == currentUserId && !u.hoTen.empty()) {
            activeCashier = u.hoTen;
            break;
        }
    }

    // 1. Clean Unified Header Card (y = 16, h = 76)
    float hdrY = 16.f;
    float hdrH = 76.f;
    drawCard(startX, hdrY, contentW, hdrH, 12.f);

    bool isAdminHistory = (currentUserRole == "Admin" || currentUserRole == "Khách");
    bool hasOpenShift = (!isAdminHistory && !currentShiftId.empty() && !shiftIsClosed);
    std::string shortOpenTime = currentShiftStartTime.size() >= 5 ? currentShiftStartTime.substr(0, 5) : currentShiftStartTime;
    // +22% font size ONLY for Staff Shift Report (Admin History stays unchanged)
    auto sfSz = [&](unsigned int sz) -> unsigned int {
        return isAdminHistory ? sz : static_cast<unsigned int>(std::round(static_cast<float>(sz) * 1.22f));
    };

    drawTxt(isAdminHistory ? "Lịch sử các ca trực" : "Chốt ca & Đối soát quỹ", startX + 22.f, hdrY + 10.f, sfSz(20), textDark, true, contentW - 340.f);
    drawTxt(
        isAdminHistory
            ? ("Tổng cộng " + std::to_string(s_cachedHistoryRecords.size()) + " phiên ca đã ghi nhận")
            : (hasOpenShift
                ? ("Ca " + currentShiftId + "  •  " + activeCashier + "  •  Mở lúc " + shortOpenTime + " (" + currentShiftDate + ")")
                : ("Chưa mở ca  •  " + activeCashier + "  •  " + getTodayDateStr())),
        startX + 22.f,
        hdrY + 45.f,
        sfSz(14),
        textMuted,
        false,
        contentW - 340.f
    );

    if (isAdminHistory && btnAdminShiftHistory) btnAdminShiftHistory->draw(window);
    if (isAdminHistory && btnShiftExportReport) btnShiftExportReport->draw(window);
    if (btnShiftRefresh) btnShiftRefresh->draw(window);

    // 2. KPI Summary Row (y = 106, h = 114)
    float kpiY = 106.f;
    float kpiH = 114.f;
    float kpiGap = 16.f;
    float kpiW = (contentW - 3.f * kpiGap) / 4.f;

    auto drawStaffKpi = [&](int idx, const std::string& label, const std::string& val, const std::string& sub,
                            const sf::Color& barCol, const sf::Color& valCol) {
        float cx = startX + static_cast<float>(idx) * (kpiW + kpiGap);
        drawCard(cx, kpiY, kpiW, kpiH, 12.f);
        RoundedRectRenderer::render(window, sf::Vector2f(cx + 16.f, kpiY + 16.f), sf::Vector2f(4.f, 20.f), 2.f, barCol);
        drawTxt(label, cx + 28.f, kpiY + 13.f, sfSz(13), textMuted, true, kpiW - 42.f);
        drawTxt(val, cx + 16.f, kpiY + 42.f, sfSz(22), valCol, true, kpiW - 32.f);
        if (!sub.empty()) {
            drawTxt(sub, cx + 16.f, kpiY + 80.f, sfSz(13), textMuted, false, kpiW - 32.f);
        }
    };

    drawStaffKpi(
        0,
        "DOANH THU HỆ THỐNG",
        hasOpenShift ? formatDongShort(shiftCalculatedSysRev) : "0 đ",
        hasOpenShift ? ("Tiền mặt HT: " + formatDongShort(shiftCalculatedCashRev)) : "Chưa có ca đang mở",
        accentBlue,
        textDark
    );
    drawStaffKpi(
        1,
        "TIỀN MẶT THỰC TẾ",
        hasOpenShift ? formatDongShort(shiftCalculatedActualCash) : "0 đ",
        "",
        sf::Color(99, 102, 241),
        textDark
    );

    bool staffBalanced = (shiftCalculatedDiff == 0);
    drawStaffKpi(
        2,
        "CHÊNH LỆCH QUỸ",
        hasOpenShift ? formatSignedDong(shiftCalculatedDiff) : "0 đ",
        "Thực tế − Hệ thống",
        (!hasOpenShift || staffBalanced) ? sf::Color(16, 185, 129) : accentRed,
        (!hasOpenShift || staffBalanced) ? accentGreen : accentRed
    );

    drawStaffKpi(
        3,
        "TRẠNG THÁI CA",
        hasOpenShift ? "Đang mở" : "Chưa mở ca",
        hasOpenShift ? currentShiftId : "",
        hasOpenShift ? sf::Color(16, 185, 129) : sf::Color(148, 163, 184),
        hasOpenShift ? accentGreen : textMuted
    );

    // 3. Body: Left Control/Info Column + Right History Table (y = 248)
    float leftCardW = std::min(436.f, std::round(contentW * 0.31f));
    float topLeftCardY = 248.f;
    float topLeftCardH = 224.f;
    drawCard(startX, topLeftCardY, leftCardW, topLeftCardH, 12.f);

    drawTxt("Kiểm đếm & Chốt ca", startX + 20.f, topLeftCardY + 14.f, sfSz(17), textDark, true, leftCardW - 40.f);
    if (isAdminHistory) {
        drawTxt("Chế độ xem lịch sử ca trực dành cho Quản lý.", startX + 20.f, topLeftCardY + 54.f, 14, textMuted, false, leftCardW - 40.f);
        drawTxt("Nhấn '← Đối soát ca' ở trên để duyệt hoặc từ chối ca.", startX + 20.f, topLeftCardY + 84.f, 14, accentBlue, false, leftCardW - 40.f);
    } else if (!hasOpenShift) {
        drawTxt("Bạn chưa có ca trực nào đang mở.", startX + 20.f, topLeftCardY + 60.f, sfSz(15), textDark, true, leftCardW - 40.f);
        drawTxt("Nhấn Mở ca để bắt đầu ghi nhận giao dịch và đối soát quỹ.", startX + 20.f, topLeftCardY + 94.f, sfSz(13), textMuted, false, leftCardW - 40.f);
        if (btnShiftOpenShift) {
            bool canOpen = !shiftActionInProgress;
            if (btnShiftOpenShift->isEnabled() != canOpen) btnShiftOpenShift->setEnabled(canOpen);
            btnShiftOpenShift->draw(window);
        }
    } else {
        drawTxt("Tiền mặt thực tế trong két (đ)", startX + 20.f, topLeftCardY + 60.f, sfSz(14), textBody, true, leftCardW - 40.f);
        if (btnShiftCloseShift) {
            bool canClose = !shiftActionInProgress;
            if (btnShiftCloseShift->isEnabled() != canClose) btnShiftCloseShift->setEnabled(canClose);
        }
        if (inputShiftActualCash) inputShiftActualCash->draw(window);
        drawRightTxt("đ", startX + leftCardW - 34.f, topLeftCardY + 107.f, sfSz(14), textMuted, true, 24.f);
        if (btnShiftCalculate) btnShiftCalculate->draw(window);
        if (btnShiftCloseShift) btnShiftCloseShift->draw(window);
    }

    // Left Bottom Card: Thông tin phiên trực
    float botLeftCardY = topLeftCardY + topLeftCardH + 14.f;
    float botLeftCardH = std::max(240.f, viewH - botLeftCardY - 24.f);
    drawCard(startX, botLeftCardY, leftCardW, botLeftCardH, 12.f);

    drawTxt("Thông tin phiên trực", startX + 20.f, botLeftCardY + 14.f, sfSz(17), textDark, true, leftCardW - 40.f);

    std::vector<std::pair<std::string, std::string>> infoRows = {
        {"Mã ca", hasOpenShift ? currentShiftId : "Chưa mở"},
        {"Thu ngân", activeCashier},
        {"Giờ mở ca", hasOpenShift ? currentShiftStartTime : "--:--"},
        {"Ngày làm việc", hasOpenShift ? currentShiftDate : getTodayDateStr()},
        {"Tiền mặt hệ thống", hasOpenShift ? formatDongShort(shiftCalculatedCashRev) : "0 đ"},
        {"Chênh lệch quỹ", hasOpenShift ? formatSignedDong(shiftCalculatedDiff) : "0 đ"}
    };
    float iRowY = botLeftCardY + 58.f;
    float iRowStep = std::min(44.f, (botLeftCardH - 76.f) / static_cast<float>(infoRows.size()));
    for (size_t i = 0; i < infoRows.size(); ++i) {
        drawTxt(infoRows[i].first, startX + 20.f, iRowY + 2.f, sfSz(14), textMuted, false, 180.f);
        drawRightTxt(infoRows[i].second, startX + leftCardW - 20.f, iRowY + 2.f, sfSz(14), textDark, true, leftCardW - 205.f);
        if (i + 1 < infoRows.size()) {
            sf::RectangleShape dl(sf::Vector2f(leftCardW - 40.f, 1.f));
            dl.setPosition(startX + 20.f, iRowY + iRowStep - 6.f);
            dl.setFillColor(sf::Color(241, 245, 249));
            window.draw(dl);
        }
        iRowY += iRowStep;
    }

    if (!shiftStatusBannerMsg.empty()) {
        float bY = botLeftCardY + botLeftCardH - 46.f;
        sf::Color bBg = shiftStatusBannerIsError ? sf::Color(254, 242, 242) : sf::Color(240, 253, 244);
        sf::Color bBr = shiftStatusBannerIsError ? sf::Color(252, 165, 165) : sf::Color(134, 239, 172);
        sf::Color bFg = shiftStatusBannerIsError ? accentRed : accentGreen;
        RoundedRectRenderer::render(window, sf::Vector2f(startX + 16.f, bY), sf::Vector2f(leftCardW - 32.f, 34.f), 8.f, bBg, 1.f, bBr);
        drawTxt(shiftStatusBannerMsg, startX + 28.f, bY + 6.f, sfSz(13), bFg, true, leftCardW - 56.f);
    }

    // 4. Right Panel: Lịch sử các ca trực (RBAC: Staff sees ONLY own shifts; Admin sees all)
    float rightPanelX = startX + leftCardW + 16.f;
    float rightPanelW = contentW - leftCardW - 16.f;
    float rightPanelY = topLeftCardY;
    float rightPanelH = std::max(440.f, viewH - rightPanelY - 24.f);
    drawCard(rightPanelX, rightPanelY, rightPanelW, rightPanelH, 12.f);

    drawTxt(isAdminHistory ? "Lịch sử ca trực toàn rạp" : "Lịch sử ca trực của bạn", rightPanelX + 22.f, rightPanelY + 14.f, sfSz(17), textDark, true, rightPanelW - 44.f);

    const auto& records = isAdminHistory ? s_cachedHistoryRecords : s_cachedStaffHistoryRecords;

    float rHeaderY = rightPanelY + 56.f;
    float rHeaderH = 38.f;
    float rRowStartY = rHeaderY + rHeaderH;
    float rRowH = 48.f;

    // Non-overlapping column model with guaranteed minimum widths + horizontal scroll on narrow windows
    const float padL = 18.f;
    const float padR = 18.f;
    const float colGutter = 14.f;
    float minW[6] = { 76.f, 200.f, 236.f, 148.f, 148.f, 122.f };
    float minTotalW = padL + padR + minW[0] + minW[1] + minW[2] + minW[3] + minW[4] + minW[5];
    float viewportW = std::max(200.f, rightPanelW - 2.f);
    float tableTotalW = std::max(viewportW, minTotalW);
    float extraW = std::max(0.f, tableTotalW - minTotalW);

    float colW[6] = {
        minW[0],
        minW[1] + std::round(extraW * 0.45f),
        minW[2] + std::round(extraW * 0.35f),
        minW[3] + std::round(extraW * 0.10f),
        minW[4] + (extraW - std::round(extraW * 0.45f) - std::round(extraW * 0.35f) - std::round(extraW * 0.10f)),
        minW[5]
    };

    float maxScrollX = std::max(0.f, tableTotalW - viewportW);
    if (shiftHistScrollX < 0.f) shiftHistScrollX = 0.f;
    if (shiftHistScrollX > maxScrollX) shiftHistScrollX = maxScrollX;

    bool hasHScroll = (maxScrollX > 1.f);
    float hScrollBarSpace = hasHScroll ? 14.f : 0.f;
    float tableBodyH = std::max(144.f, rightPanelH - (rRowStartY - rightPanelY) - 62.f - hScrollBarSpace);
    int rowsPerPage = std::max(1, static_cast<int>(tableBodyH / rRowH));
    int totalPages = std::max(1, static_cast<int>((records.size() + rowsPerPage - 1) / rowsPerPage));
    if (shiftCurrentPage >= totalPages) shiftCurrentPage = totalPages - 1;
    if (shiftCurrentPage < 0) shiftCurrentPage = 0;

    int startIdx = shiftCurrentPage * rowsPerPage;
    int endIdx = std::min(startIdx + rowsPerPage, static_cast<int>(records.size()));

    float tableClipH = rHeaderH + static_cast<float>(rowsPerPage) * rRowH + 2.f;

    // Clipped view for table header & rows so narrow windows scroll cleanly without spilling out
    sf::View prevView = window.getView();
    sf::View tblView(sf::FloatRect(rightPanelX + 1.f + shiftHistScrollX, rHeaderY, viewportW, tableClipH));
    tblView.setViewport(sf::FloatRect(
        (rightPanelX + 1.f) / viewW,
        rHeaderY / viewH,
        viewportW / viewW,
        tableClipH / viewH
    ));
    window.setView(tblView);

    float tblOriginX = rightPanelX + 1.f;
    float colX[6];
    colX[0] = tblOriginX + padL;
    for (int k = 1; k < 6; ++k) {
        colX[k] = colX[k - 1] + colW[k - 1];
    }

    sf::RectangleShape rthBg(sf::Vector2f(tableTotalW, rHeaderH));
    rthBg.setPosition(tblOriginX, rHeaderY);
    rthBg.setFillColor(sf::Color(248, 250, 252));
    window.draw(rthBg);

    sf::RectangleShape rthTop(sf::Vector2f(tableTotalW, 1.f));
    rthTop.setPosition(tblOriginX, rHeaderY);
    rthTop.setFillColor(sf::Color(226, 232, 240));
    window.draw(rthTop);

    sf::RectangleShape rthBot(sf::Vector2f(tableTotalW, 1.f));
    rthBot.setPosition(tblOriginX, rHeaderY + rHeaderH);
    rthBot.setFillColor(sf::Color(226, 232, 240));
    window.draw(rthBot);

    drawTxt("MÃ CA", colX[0], rHeaderY + 9.f, sfSz(12), textMuted, true, colW[0] - colGutter);
    drawTxt("THU NGÂN", colX[1], rHeaderY + 9.f, sfSz(12), textMuted, true, colW[1] - colGutter);
    drawTxt("NGÀY / GIỜ", colX[2], rHeaderY + 9.f, sfSz(12), textMuted, true, colW[2] - colGutter);
    drawRightTxt("HỆ THỐNG", colX[3] + colW[3] - colGutter, rHeaderY + 9.f, sfSz(12), textMuted, true, colW[3] - colGutter);
    drawRightTxt("THỰC TẾ", colX[4] + colW[4] - colGutter, rHeaderY + 9.f, sfSz(12), textMuted, true, colW[4] - colGutter);
    drawCenteredTxt("TRẠNG THÁI", colX[5] + colW[5] * 0.5f, rHeaderY + 19.f, sfSz(12), textMuted, true, colW[5] - 8.f);

    if (records.empty()) {
        drawCenteredTxt(
            isAdminHistory ? "Chưa có lịch sử ca trực nào." : "Bạn chưa có ca trực nào trong lịch sử.",
            tblOriginX + shiftHistScrollX + viewportW * 0.5f,
            rRowStartY + 80.f,
            sfSz(15),
            textMuted,
            false,
            viewportW - 40.f
        );
    } else {
        for (int i = startIdx; i < endIdx; ++i) {
            const auto& r = records[i];
            float ry = rRowStartY + static_cast<float>(i - startIdx) * rRowH;

            sf::RectangleShape rDiv(sf::Vector2f(tableTotalW - padL - padR, 1.f));
            rDiv.setPosition(tblOriginX + padL, ry + rRowH);
            rDiv.setFillColor(sf::Color(241, 245, 249));
            window.draw(rDiv);

            drawTxt(r.maCa, colX[0], ry + 11.f, sfSz(14), accentBlue, true, colW[0] - colGutter);
            drawTxt(r.tenNV, colX[1], ry + 11.f, sfSz(14), textDark, true, colW[1] - colGutter);
            drawTxt(r.ngayLam + "  " + formatShiftTimeShort(r.gioBatDau, r.gioKetThuc), colX[2], ry + 12.f, sfSz(13), textMuted, false, colW[2] - colGutter);
            drawRightTxt(formatDongShort(r.doanhThu), colX[3] + colW[3] - colGutter, ry + 11.f, sfSz(14), textDark, true, colW[3] - colGutter);
            drawRightTxt(formatDongShort(r.tienThucTe), colX[4] + colW[4] - colGutter, ry + 11.f, sfSz(14), textBody, false, colW[4] - colGutter);

            sf::Color sBg, sBr, sFg, sDot;
            getShiftStatusColors(r.trangThai, sBg, sBr, sFg, sDot);
            std::string sText = getShiftStatusLabel(r.trangThai);
            float sPillW = std::min(colW[5] - 10.f, 108.f);
            float pillCenterX = colX[5] + colW[5] * 0.5f;
            RoundedRectRenderer::render(window, sf::Vector2f(pillCenterX - sPillW * 0.5f, ry + 10.f), sf::Vector2f(sPillW, 28.f), 14.f, sBg, 1.f, sBr);
            drawCenteredTxt(sText, pillCenterX, ry + 24.f, sfSz(12), sFg, true, sPillW - 10.f);
        }
    }

    window.setView(prevView);

    // Sleek horizontal scrollbar indicator when window is narrow
    if (hasHScroll) {
        float sbY = rHeaderY + tableClipH + 4.f;
        float sbX = rightPanelX + 20.f;
        float sbTrackW = rightPanelW - 40.f;
        RoundedRectRenderer::render(window, sf::Vector2f(sbX, sbY), sf::Vector2f(sbTrackW, 6.f), 3.f, sf::Color(226, 232, 240));
        float thumbW = std::max(44.f, sbTrackW * (viewportW / tableTotalW));
        float thumbX = sbX + (maxScrollX > 0.f ? (shiftHistScrollX / maxScrollX) * (sbTrackW - thumbW) : 0.f);
        RoundedRectRenderer::render(window, sf::Vector2f(thumbX, sbY), sf::Vector2f(thumbW, 6.f), 3.f, sf::Color(148, 163, 184));
    }

    // Pagination footer
    float pagY = rightPanelY + rightPanelH - 46.f;
    std::string footStr = "Hiển thị " + std::to_string(records.empty() ? 0 : startIdx + 1) + " - " + std::to_string(endIdx) + " / " + std::to_string(records.size()) + " ca";
    drawTxt(footStr, rightPanelX + 22.f, pagY + 5.f, sfSz(13), textMuted, true, 360.f);

    if (btnShiftPrevPage) {
        bool canPrev = (shiftCurrentPage > 0);
        if (btnShiftPrevPage->isEnabled() != canPrev) btnShiftPrevPage->setEnabled(canPrev);
        btnShiftPrevPage->draw(window);
    }

    RoundedRectRenderer::render(window, sf::Vector2f(rightPanelX + rightPanelW - 112.f, pagY), sf::Vector2f(30.f, 32.f), 6.f, sf::Color(224, 242, 254), 1.f, sf::Color(186, 230, 253));
    drawCenteredTxt(std::to_string(shiftCurrentPage + 1), rightPanelX + rightPanelW - 97.f, pagY + 16.f, sfSz(13), accentBlue, true, 24.f);

    if (btnShiftNextPage) {
        bool canNext = (shiftCurrentPage + 1 < totalPages);
        if (btnShiftNextPage->isEnabled() != canNext) btnShiftNextPage->setEnabled(canNext);
        btnShiftNextPage->draw(window);
    }
}

} // namespace UI
