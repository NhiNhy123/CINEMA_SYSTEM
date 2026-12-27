#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define byte win_byte_override
#include <windows.h>
#undef byte
#endif

#include "../../include/UI/CinemaUIApp.h"
#include "../../include/UI/CinemaUIApp_ShowtimeHelpers.h"
#include "../../include/ActivityLog.h"
#include "../../include/SysLog.h"
#include "../../include/DateFormat.h"

#include <iomanip>
#include <sstream>
#include <ctime>
#include <fstream>
#include <algorithm>
#include <iostream>
#include <cmath>
#include <sqlite3.h>
#include <set>
#include <map>

#include "../../include/UI/CinemaUIApp_ShowtimeHelpers.h"

namespace UI {


CinemaUIApp::CinemaUIApp()
    : isLoggedIn(false),
      currentUserId("U001"),
      currentUserName("Chưa đăng nhập"),
      currentUserRole("Admin"),
      loginErrorMsg(""),
      currentTab(ActiveTab::Reports),
      sidebarWidth(250.f),
      topbarHeight(68.f),
      movieSubTab(0),
      selectedMovieRowIdx(-1),
      selectedGenreRowIdx(-1),
      selectedGenreChoiceIdx(0),
      movieAgeFilter(""),
      moviePosActive(true),
      movieCurrentPage(0),
      showMovieSpotlight(false),
      spotlightMovieIdx(-1),
      showAgeInputDialog(false),
      bookingTotalPrice(0.0),
      posSeatTotal(0.0),
      posFnbTotal(0.0),
      posGrandTotal(0.0),
      posSelectedMovieIdx(0),
      posSelectedShowtimeIdx(0),
      posShowSeatMap(true),
      showtimeSubTab(0),
      selectedShowtimeRowIdx(0),
      showtimeCurrentPage(0),
      stLastValidMinutes(540),
      stDateFilterVal(""),
      stRoomFilterVal(""),
      stFormMovieIdx(0),
      stFormRoomIdx(0),
      stCleaningMinutes(15),
      selectedRoomRowIdx(0),
      roomCurrentPage(0),
      roomSearchQuery(""),
      roomFilterType(0),
      roomFormTechIdx(0),
      roomFormCapacity(12),
      roomFormStatusIdx(0),
      seatSubTab(0),
      seatSelectedRoomId("R01"),
      seatViewMode(1),
      seatZoomLevel(1.0f),
      seatListPage(0),
      seatListSearchQuery(""),
      selectedSeatRowIdx(-1),
      selectedSeatTypeRowIdx(0),
      seatTypeFilterIdx(0),
      seatFormTypeCode("SEAT-STD-05"),
      seatTypeColorIdx(0),
      seatTypeSaleActive(true),
      comboItem1Idx(0),
      comboItem1Qty(1),
      comboItem2Idx(1),
      comboItem2Qty(1),
      selectedPromoRowIdx(0),
      promoCurrentPage(0),
      promoFilterTab(0),
      promoScopeVal("All"),
      selectedStaffRowIdx(0),
      staffCurrentPage(0),
      staffFilterTab(0),
      staffFormResigned(false),
      selectedAccountRowIdx(0),
      accountCurrentPage(0),
      accountFilterTab(0),
      accountShowPassword(false),
      auditFilterType(0),
      auditCurrentPage(0),
      auditTableFilterVal(""),
      auditDateFilterVal(""),
      reportFilterTab(0),
      reportCurrentPage(0),
      reportSearchQuery(""),
      reportTotalRevenue(0.0),
      reportCashRevenue(0.0),
      reportQrRevenue(0.0),
      reportCardRevenue(0.0),
      reportTicketCount(0),
      reportFnbCount(0),
      reportTotalTxCount(0),
      reportCashDifference(0.0),
      reportIsBalanced(true)
{
}

bool CinemaUIApp::init() {
    Theme::loadFonts();

    // Create main window 1728 x 972 at 60 FPS
    window.create(
        sf::VideoMode(1728, 972),
        toSfString("HỆ THỐNG QUẢN LÝ RẠP CHIẾU PHIM - CINEMA MANAGEMENT SYSTEM"),
        sf::Style::Close | sf::Style::Titlebar
    );
    window.setFramerateLimit(60);

    if (cinemaLogoTexture.loadFromFile("assets/cinema_logo.png")) {
        cinemaLogoTexture.setSmooth(true);
        cinemaLogoSprite.setTexture(cinemaLogoTexture);
    }

    loadDataFromDatabase();
    setupLoginView();
    setupUIComponents();

    return true;
}

void CinemaUIApp::loadDataFromDatabase() {
    movieList.clear();
    roomList.clear();
    allSeats.clear();
    showtimeList.clear();
    fnbList.clear();
    genreList.clear();
    customerList.clear();
    promoList.clear();
    shiftList.clear();
    invoiceList.clear();
    ticketList.clear();
    staffUserList.clear();

    // Read real data directly from SQLite DATA/cinema.db via Database class
    db.docDanhSachPhim(movieList);
    db.docDanhSachPhong(roomList);
    db.docDanhSachGhe(allSeats);
    db.docDanhSachSuatChieu(showtimeList);
    db.docDanhSachFAndB(fnbList);
    db.docDanhSachTheLoai(genreList);
    db.docDanhSachUsers(customerList);
    db.docDanhSachKhuyenMai(promoList);
    db.docDanhSachCa(shiftList);
    db.docDanhSachHoaDon(invoiceList);
    db.docDanhSachVe(ticketList);

    // Load staff & admin accounts from SQLite users table
    sqlite3* database = nullptr;
    if (sqlite3_open("DATA/cinema.db", &database) == SQLITE_OK && database != nullptr) {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "SELECT maNguoiDung,hoTen,soDienThoai,email,ngaySinh,gioiTinh,cccd,"
            "taiKhoan,matKhau,vaiTro,trangThaiLamViec,trangThaiTaiKhoan "
            "FROM users WHERE vaiTro IN ('Admin','Staff') ORDER BY rowid";
        if (sqlite3_prepare_v2(database, sql, -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                auto colStr = [&](int c) -> std::string {
                    const unsigned char* txt = sqlite3_column_text(stmt, c);
                    return txt ? reinterpret_cast<const char*>(txt) : "";
                };
                StaffAccountInfo info;
                info.maNguoiDung = colStr(0);
                info.hoTen = colStr(1);
                info.soDienThoai = colStr(2);
                info.email = colStr(3);
                info.ngaySinh = colStr(4);
                info.gioiTinh = colStr(5);
                info.cccd = colStr(6);
                if (info.cccd.find('E') != std::string::npos || info.cccd.find('e') != std::string::npos) {
                    try {
                        long double v = std::stold(info.cccd);
                        if (v >= 0.0L && v < 1e15L) {
                            std::ostringstream cOss;
                            cOss << static_cast<long long>(std::llround(v));
                            std::string digits = cOss.str();
                            if (digits.size() < 12) digits.insert(0, 12 - digits.size(), '0');
                            info.cccd = digits;
                        }
                    } catch (...) {}
                }
                info.taiKhoan = colStr(7);
                info.matKhau = colStr(8);
                info.vaiTro = colStr(9);
                info.trangThaiLamViec = colStr(10);
                info.trangThaiTaiKhoan = colStr(11);
                staffUserList.push_back(info);
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(database);
    }

    fnbQuantities.assign(fnbList.size(), 0);
    reloadMoviePosterTextures();
    reloadFnbImageTextures();
}


void CinemaUIApp::setupUIComponents() {
    setupNavigation();

    // Top Bar Search
    searchBar = std::unique_ptr<GlobalSearchBar>(new GlobalSearchBar(
        sf::Vector2f(sidebarWidth + 24.f, (topbarHeight - 40.f) / 2.0f),
        sf::Vector2f(450.f, 40.f),
        "Tìm kiếm phim, lịch chiếu, khách hàng, vé..."
    ));

    // Confirm Modal Dialog
    confirmPopup = std::unique_ptr<UserSelectPopup>(new UserSelectPopup(sf::Vector2f(1728.f, 972.f)));

    // Initialize Action Buttons for All 13 Tabs (Linked from Cinema_main.cpp)
    float btnTopY = topbarHeight + 20.f;
    float rightBtnX = sidebarWidth + 1360.f + 30.f - 210.f; // ~1460.f

    btnCheckInTicket = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Soat Ve Check-in",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnCheckInTicket->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "SOÁT VÉ / CHECK-IN PHÒNG CHIẾU",
            "Xác nhận quét mã vé xem phim và cho phép khách vào phòng chiếu?",
            ButtonStyle::Primary,
            "Quét & Vào Cửa",
            "Đóng"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "CHECKIN_VE", "Soát vé thành công cho phòng chiếu");
        });
    });

    btnAddCustomer = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Dang Ky Hoi Vien",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnAddCustomer->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "ĐĂNG KÝ HỘI VIÊN C-FRIEND",
            "Đăng ký thẻ thành viên mới để nhận tích lũy điểm 5% và ưu đãi sinh nhật?",
            ButtonStyle::Primary,
            "Đăng Ký Ngay",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "DANG_KY_CRM", "Đăng ký hội viên C-Friend thành công");
        });
    });

    btnReportAll = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Tat Ca",
        sf::Vector2f(rightBtnX - 320.f, btnTopY),
        sf::Vector2f(100.f, 36.f),
        ButtonStyle::Primary,
        6.f
    ));
    btnReportCash = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Tien Mat",
        sf::Vector2f(rightBtnX - 210.f, btnTopY),
        sf::Vector2f(100.f, 36.f),
        ButtonStyle::Dark,
        6.f
    ));
    btnReportBank = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "The / QR",
        sf::Vector2f(rightBtnX - 100.f, btnTopY),
        sf::Vector2f(100.f, 36.f),
        ButtonStyle::Dark,
        6.f
    ));

    btnAddRoom = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Them Phong Chieu",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnAddRoom->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "THÊM PHÒNG CHIẾU MỚI",
            "Thêm phòng chiếu R08 (2D/3D Laser, Sức chứa: 120 Ghế, Dolby Atmos 7.1)?",
            ButtonStyle::Primary,
            "Thêm Phòng",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            Room r("R08", "Phòng Chiếu 8", "2D", 120, "HoatDong");
            roomList.push_back(r);
            db.ghiDanhSachPhong(roomList);
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_PHONG", "Thêm phòng chiếu mới: R08");
        });
    });

    btnAutoGenerateSeats = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Tao So Do Ghe",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnAutoGenerateSeats->setOnClick([this]() {
        if (!confirmPopup) return;
        std::string targetRoomId = seatSelectedRoomId;
        if (targetRoomId.empty() && !roomList.empty()) targetRoomId = roomList[0].getMaPhong();
        int targetCap = 120;
        std::string targetRoomName = targetRoomId;
        for (const auto& rm : roomList) {
            if (rm.getMaPhong() == targetRoomId) {
                targetCap = std::max(1, rm.getSucChua());
                targetRoomName = rm.getTenPhong();
                break;
            }
        }
        confirmPopup->show(
            "TỰ ĐỘNG SINH SƠ ĐỒ GHẾ",
            "Tự động tính toán và tạo sơ đồ ghế tiêu chuẩn (" + std::to_string(targetCap) + " chỗ) cho phòng " + targetRoomName + " (" + targetRoomId + ")?",
            ButtonStyle::Primary,
            "Tạo Tự Động",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this, targetRoomId, targetCap, targetRoomName]() {
            if (targetRoomId.empty()) return;
            for (const auto& s : allSeats) {
                if (s.getMaPhong() == targetRoomId && isSeatBookedInRoom(targetRoomId, s.getMaGhe())) {
                    if (confirmPopup) {
                        confirmPopup->show("CẢNH BÁO NGHIỆP VỤ", "Phòng " + targetRoomName + " đang có ghế đã bán vé trong suất chiếu sắp tới. Không thể tạo đè sơ đồ!", ButtonStyle::Danger, "Đóng", "");
                    }
                    return;
                }
            }

            std::vector<Seat> backupSeats = allSeats;
            allSeats.erase(std::remove_if(allSeats.begin(), allSeats.end(), [&](const Seat& s) {
                return s.getMaPhong() == targetRoomId;
            }), allSeats.end());

            double stdPrice = 100000.0;
            double vipPrice = 150000.0;
            double cplPrice = 200000.0;
            bool hasStd = false, hasVip = false, hasCpl = false;
            for (const auto& st : seatTypeList) {
                if (st.tenLoai == "Standard" && st.kichHoatBan) { stdPrice = st.donGia; hasStd = true; }
                else if (st.tenLoai == "VIP" && st.kichHoatBan) { vipPrice = st.donGia; hasVip = true; }
                else if ((st.tenLoai == "Couple" || st.tenLoai == "Sweetbox") && st.kichHoatBan) { cplPrice = st.donGia; hasCpl = true; }
            }
            std::string fallbackType = !seatTypeList.empty() ? seatTypeList[0].tenLoai : "Standard";
            double fallbackPrice = !seatTypeList.empty() ? seatTypeList[0].donGia : 100000.0;

            int colsPerRow = (targetCap <= 24) ? 6 : ((targetCap <= 60) ? 10 : ((targetCap <= 120) ? 12 : 15));
            int remainingSlots = targetCap;
            int totalRowsEst = (targetCap + colsPerRow - 1) / colsPerRow;
            int rowIdx = 0;
            int createdRecords = 0;

            while (remainingSlots > 0 && rowIdx < 26) {
                char rowChar = static_cast<char>('A' + rowIdx);
                int rowSlots = std::min(colsPerRow, remainingSlots);
                bool isLastRow = (remainingSlots <= colsPerRow);

                if (isLastRow && hasCpl && rowSlots >= 4 && (rowSlots % 2 == 0)) {
                    for (int c = 1; c < rowSlots; c += 2) {
                        std::string pairCode = std::string(1, rowChar) + std::to_string(c) + "-" + std::to_string(c + 1);
                        allSeats.push_back(Seat(pairCode, targetRoomId, "Couple", cplPrice, "Trong"));
                        createdRecords++;
                    }
                } else {
                    std::string rType = fallbackType;
                    double rPrice = fallbackPrice;
                    if (rowIdx < std::max(1, totalRowsEst / 3) && hasStd) {
                        rType = "Standard"; rPrice = stdPrice;
                    } else if (hasVip) {
                        rType = "VIP"; rPrice = vipPrice;
                    } else if (hasStd) {
                        rType = "Standard"; rPrice = stdPrice;
                    }
                    for (int c = 1; c <= rowSlots; ++c) {
                        std::string code = std::string(1, rowChar) + std::to_string(c);
                        allSeats.push_back(Seat(code, targetRoomId, rType, rPrice, "Trong"));
                        createdRecords++;
                    }
                }
                remainingSlots -= rowSlots;
                rowIdx++;
            }

            if (!db.ghiDanhSachGhe(allSeats)) {
                allSeats = backupSeats;
                if (confirmPopup) {
                    confirmPopup->show("LỖI CƠ SỞ DỮ LIỆU", "Không thể lưu sơ đồ ghế mới vào cơ sở dữ liệu SQLite!", ButtonStyle::Danger, "Đóng", "");
                }
                return;
            }

            seatSelectedCodes.clear();
            refreshSeatsRoomDropdown();
            refreshShowtimesDropdowns();
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "TAO_GHE_TU_DONG", "Khởi tạo sơ đồ " + std::to_string(targetCap) + " chỗ (" + std::to_string(createdRecords) + " ghế) cho phòng " + targetRoomId);
            if (confirmPopup) {
                confirmPopup->show("THÀNH CÔNG", "Đã tạo tự động sơ đồ " + std::to_string(targetCap) + " chỗ (" + std::to_string(createdRecords) + " ghế) cho phòng " + targetRoomName + "!", ButtonStyle::Primary, "Đóng", "");
            }
        });
    });

    btnAddShowtime = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Them Suat Chieu",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnAddShowtime->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "THÊM SUẤT CHIẾU MỚI",
            "Xếp lịch suất chiếu mới cho phim LAT MAT 7 tại Phòng R01 lúc 21:00 - 23:15?",
            ButtonStyle::Primary,
            "Thêm Suất Chiếu",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            Showtime sc("SC99", "P01", "R01", "10/11/2026", "21:00", "23:15", 85000.0);
            showtimeList.push_back(sc);
            if (!db.ghiDanhSachSuatChieu(showtimeList)) {
                showtimeList.pop_back();
                if (confirmPopup) confirmPopup->show("LỖI CƠ SỞ DỮ LIỆU", "Không thể lưu suất chiếu xuống cơ sở dữ liệu!", ButtonStyle::Danger, "Đóng", "");
                return;
            }
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_SUAT_CHIEU", "Thêm suất chiếu mới: SC99");
        });
    });

    btnManageGenres = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "The Loai Phim",
        sf::Vector2f(rightBtnX - 160.f, topbarHeight + 20.f),
        sf::Vector2f(150.f, 38.f),
        ButtonStyle::Dark,
        8.f
    ));
    btnManageGenres->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "QUẢN LÝ THỂ LOẠI PHIM",
            "Cập nhật danh mục thể loại phim: Hành Động, Hài Hước, Kinh Dị, Hoạt Hình, Tâm Lý?",
            ButtonStyle::Primary,
            "Đồng Bộ Thể Loại",
            "Đóng"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "QUAN_LY_THE_LOAI", "Cập nhật thể loại phim thành công");
        });
    });

    btnAddFnb = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Them Mat Hang F&B",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnAddFnb->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "THÊM MẶT HÀNG F&B MỚI",
            "Thêm sản phẩm mới vào thực đơn quầy bắp nước CineStar?",
            ButtonStyle::Primary,
            "Thêm Vào Menu",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            FoodAndBeverage f("FB99", "Bắp Rang Bơ Phô Mai Đặc Biệt", "Bap", 75000.0, "DangKinhDoanh");
            fnbList.push_back(f);
            fnbQuantities.push_back(0);
            db.ghiDanhSachFAndB(fnbList);
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_FNB", "Thêm sản phẩm F&B: FB99");
        });
    });

    btnApproveShift = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Duyet Bao Cao Ca",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnApproveShift->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "DUYỆT BÁO CÁO KẾT TOÁN CA",
            "Phê duyệt kết toán quỹ tiền mặt và doanh thu cho ca làm việc hiện tại?",
            ButtonStyle::Primary,
            "Duyệt Báo Cáo",
            "Đóng"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "DUYET_BAO_CAO_CA", "Phê duyệt báo cáo ca trực thành công");
        });
    });

    btnCloseShift = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Chot Ca & Nop Tien",
        sf::Vector2f(rightBtnX - 220.f, btnTopY),
        sf::Vector2f(200.f, 38.f),
        ButtonStyle::Dark,
        8.f
    ));
    btnCloseShift->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "CHỐT CA LÀM VIỆC & NỘP DOANH THU",
            "Khóa sổ ca làm việc, in phiếu nộp tiền mặt và bàn giao ca trực tiếp theo?",
            ButtonStyle::Primary,
            "Chốt Ca Ngay",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "CHOT_CA", "Chốt ca làm việc và nộp tiền thành công");
        });
    });

    btnAddPromo = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Them Khuyen Mai",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnAddPromo->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "THÊM CHƯƠNG TRÌNH KHUYẾN MÃI",
            "Tạo chương trình khuyến mãi / Voucher giảm giá mới cho rạp CineStar?",
            ButtonStyle::Primary,
            "Tạo Khuyến Mãi",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_KHUYEN_MAI", "Tạo chương trình khuyến mãi mới thành công");
        });
    });

    btnAddStaff = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "+ Them Nhan Vien",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnAddStaff->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "THÊM NHÂN VIÊN MỚI",
            "Tạo hồ sơ nhân sự mới và cấp quyền truy cập hệ thống CineStar?",
            ButtonStyle::Primary,
            "Tạo Nhân Sự",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "THEM_NHAN_SU", "Tạo nhân sự mới thành công");
        });
    });

    btnChangePassword = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Doi Mat Khau",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnChangePassword->setOnClick([this]() {
        if (!confirmPopup) return;
        confirmPopup->show(
            "ĐỔI MẬT KHẨU TRUY CẬP",
            "Cập nhật mật khẩu tài khoản bảo mật định kỳ 90 ngày của hệ thống?",
            ButtonStyle::Primary,
            "Lưu Mật Khẩu",
            "Hủy"
        );
        confirmPopup->setOnConfirm([this]() {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "DOI_MAT_KHAU", "Đổi mật khẩu tài khoản thành công");
        });
    });

    btnRefreshLogs = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Lam Moi Nhat Ky",
        sf::Vector2f(rightBtnX, btnTopY),
        sf::Vector2f(210.f, 38.f),
        ButtonStyle::Primary,
        8.f
    ));
    btnRefreshLogs->setOnClick([this]() {
        setupLogsView();
        if (confirmPopup) {
            confirmPopup->show(
                "ĐỒNG BỘ NHẬT KÝ HỆ THỐNG",
                "Đã tải lại toàn bộ nhật ký kiểm toán mới nhất từ SQLite (DATA/cinema.db)!",
                ButtonStyle::Primary,
                "OK",
                "Đóng"
            );
        }
    });

    setupDashboardView();
    setupMoviesView();
    setupRoomsView();
    setupSeatsView();
    setupSeatBookingView();
    setupCRMView();
    setupShiftReportView();
    setupConcessionsView();
    setupShowtimesView();
    setupPromotionsView();
    setupStaffView();
    setupAccountsView();
    setupLogsView();
    setupReportsView();
}

void CinemaUIApp::setupNavigation() {
    std::vector<std::pair<std::string, ActiveTab>> navItems;
    if (currentUserRole == "Admin") {
        navItems = {
            {"Quản lý Doanh thu",    ActiveTab::Reports},
            {"Quản lý phòng",        ActiveTab::Rooms},
            {"Quản lý ghế",          ActiveTab::Seats},
            {"Quản lý suất chiếu",   ActiveTab::Showtimes},
            {"Phim & Thể loại",      ActiveTab::Movies},
            {"Quản lý F&B",          ActiveTab::Concessions},
            {"Quản lý Báo cáo ca",   ActiveTab::ShiftReport},
            {"Khuyến mãi SK",        ActiveTab::Promotions},
            {"Quản lý nhân sự",      ActiveTab::Staff},
            {"Quản lý tài khoản",    ActiveTab::Accounts},
            {"Nhật ký hoạt động",    ActiveTab::SystemLogs}
        };
    } else {
        navItems = {
            {"Bán vé (POS)",         ActiveTab::SeatBooking},
            {"Khách hàng (CRM)",     ActiveTab::CRM},
            {"Chốt ca & Báo cáo",    ActiveTab::ShiftReport}
        };
    }

    navButtons.clear();
    float startY = (currentUserRole == "Admin") ? 72.f : 92.f;
    float itemH = 39.f;

    for (size_t i = 0; i < navItems.size(); ++i) {
        auto btn = std::unique_ptr<RoundRectButton>(new RoundRectButton(
            "",
            sf::Vector2f(0.f, startY + static_cast<float>(i) * itemH),
            sf::Vector2f(sidebarWidth, itemH),
            ButtonStyle::Dark,
            0.f
        ));

        ActiveTab targetTab = navItems[i].second;
        btn->setOnClick([this, targetTab]() {
            currentTab = targetTab;
            if (targetTab == ActiveTab::Reports) {
                reloadReportsData();
            } else if (targetTab == ActiveTab::Concessions) {
                auto rIndices = getRetailFnbIndices();
                std::vector<std::string> retailOpts;
                for (int ri : rIndices) {
                    if (ri >= 0 && ri < static_cast<int>(fnbList.size())) {
                        retailOpts.push_back(fnbList[ri].getTenMatHang() + " (" + std::to_string(static_cast<long long>(fnbList[ri].getGiaTien())) + " đ)");
                    }
                }
                if (retailOpts.empty()) retailOpts.push_back("Chọn món lẻ...");
                if (comboItem1Dropdown) comboItem1Dropdown->setOptions(retailOpts, (comboItem1Idx >= 0 && comboItem1Idx < static_cast<int>(retailOpts.size())) ? comboItem1Idx : 0);
                if (comboItem2Dropdown) comboItem2Dropdown->setOptions(retailOpts, (comboItem2Idx >= 0 && comboItem2Idx < static_cast<int>(retailOpts.size())) ? comboItem2Idx : (retailOpts.size() > 1 ? 1 : 0));
            } else if (targetTab == ActiveTab::SeatBooking) {
                refreshPosShowtimesDropdown();
                refreshSeatsForShowtime(currentShowtimeId);
            } else if (targetTab == ActiveTab::CRM) {
                if (currentTab != ActiveTab::CRM) {
                    switchCrmSubTab(0);
                }
                reloadCRMData();
            } else if (targetTab == ActiveTab::ShiftReport) {
                adminShowHistorySubView = false;
                adminShiftPickerOpen = false;
                adminSelectedShiftId.clear();
                adminSelectedShiftIdx = -1;
                reloadShiftReportData();
            } else if (targetTab == ActiveTab::Showtimes) {
                refreshShowtimesDropdowns();
            } else if (targetTab == ActiveTab::Promotions) {
                refreshPromoScopeDropdown();
            } else if (targetTab == ActiveTab::Staff) {
                if (!staffUserList.empty()) {
                    if (selectedStaffRowIdx < 0 || selectedStaffRowIdx >= static_cast<int>(staffUserList.size())) {
                        selectedStaffRowIdx = 0;
                    }
                    syncStaffSelectionToForm(selectedStaffRowIdx);
                }
            } else if (targetTab == ActiveTab::Accounts) {
                refreshAccountEmployeeDropdown();
                if (!staffUserList.empty()) {
                    if (selectedAccountRowIdx < 0 || selectedAccountRowIdx >= static_cast<int>(staffUserList.size())) {
                        selectedAccountRowIdx = 0;
                    }
                    syncAccountSelectionToForm(selectedAccountRowIdx);
                }
            } else if (targetTab == ActiveTab::Rooms) {
                if (!roomList.empty()) {
                    if (selectedRoomRowIdx < 0 || selectedRoomRowIdx >= static_cast<int>(roomList.size())) {
                        selectedRoomRowIdx = 0;
                    }
                    syncRoomSelectionToForm(selectedRoomRowIdx);
                }
            }
        });

        navButtons.push_back(std::move(btn));
    }

    // Logout button at bottom of sidebar
    btnLogout = std::unique_ptr<RoundRectButton>(new RoundRectButton(
        "Đăng Xuất",
        sf::Vector2f(26.f, 918.f),
        sf::Vector2f(sidebarWidth - 52.f, 28.f),
        ButtonStyle::Danger,
        Theme::RadiusSmall
    ));

    btnLogout->setOnClick([this]() {
        if (currentUserRole != "Admin" && !currentShiftId.empty() && !shiftIsClosed) {
            if (confirmPopup) {
                confirmPopup->show(
                    "CHƯA CHỐT CA TRỰC",
                    "Bạn chưa thực hiện Khóa sổ & Chốt ca!\nVui lòng vào mục 'Chốt ca & Báo cáo' để bàn giao và chốt ca trước khi đăng xuất.",
                    ButtonStyle::Danger,
                    "Đã hiểu",
                    ""
                );
            }
            return;
        }
        if (isLoggedIn) {
            ActivityLog::ghiNhan(currentUserId, currentUserRole, "DANG_XUAT", "Đăng xuất khỏi hệ thống");
        }
        isLoggedIn = false;
        loginInputUser->setText("");
        loginInputPass->setText("");
        loginErrorMsg = "";
    });
}


void CinemaUIApp::run() {
    sf::Clock clock;
    while (window.isOpen()) {
        float dt = clock.restart().asSeconds();
        handleEvents();
        update(dt);
        render();
    }
}

void CinemaUIApp::handleEvents() {
    sf::Event event;
    while (window.pollEvent(event)) {
        if (event.type == sf::Event::Closed) {
            window.close();
            return;
        }

        sf::Vector2i pixelMouse = sf::Mouse::getPosition(window);
        sf::Vector2f mousePos = window.mapPixelToCoords(pixelMouse);
        if (event.type == sf::Event::MouseButtonPressed || event.type == sf::Event::MouseButtonReleased) {
            mousePos = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y));
        } else if (event.type == sf::Event::MouseMoved) {
            mousePos = window.mapPixelToCoords(sf::Vector2i(event.mouseMove.x, event.mouseMove.y));
        } else if (event.type == sf::Event::MouseWheelScrolled) {
            mousePos = window.mapPixelToCoords(sf::Vector2i(event.mouseWheelScroll.x, event.mouseWheelScroll.y));
        }

        // ==========================================
        // 1. IF NOT LOGGED IN -> ONLY PROCESS LOGIN
        // ==========================================
        if (!isLoggedIn) {
            if (event.type == sf::Event::KeyPressed && (event.key.code == sf::Keyboard::Return || event.key.code == sf::Keyboard::Enter || event.key.code == sf::Keyboard::Tab)) {
                if (loginInputUser && loginInputUser->getFocused()) {
                    loginInputUser->setFocused(false);
                    if (loginInputPass) loginInputPass->setFocused(true);
                    continue;
                }
                if (event.key.code == sf::Keyboard::Tab && loginInputPass && loginInputPass->getFocused()) {
                    loginInputPass->setFocused(false);
                    if (loginInputUser) loginInputUser->setFocused(true);
                    continue;
                }
                std::string u = loginInputUser ? loginInputUser->getText() : "";
                std::string p = loginInputPass ? loginInputPass->getText() : "";
                authenticateUser(u, p);
                continue;
            }
            if (loginInputUser) {
                if (event.type == sf::Event::MouseButtonPressed) loginInputUser->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                else if (event.type == sf::Event::TextEntered) loginInputUser->handleTextEntered(event.text.unicode);
            }
            if (loginInputPass) {
                if (event.type == sf::Event::MouseButtonPressed) loginInputPass->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                else if (event.type == sf::Event::TextEntered) loginInputPass->handleTextEntered(event.text.unicode);
            }
            if (chkRememberMe) {
                if (event.type == sf::Event::MouseMoved) chkRememberMe->handleMouseMove(mousePos);
                else if (event.type == sf::Event::MouseButtonPressed) chkRememberMe->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            }
            if (btnLogin) {
                if (event.type == sf::Event::MouseMoved) btnLogin->handleMouseMove(mousePos);
                else if (event.type == sf::Event::MouseButtonPressed) btnLogin->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                else if (event.type == sf::Event::MouseButtonReleased) btnLogin->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            }
            continue;
        }

        // ==========================================
        // 2. LOGGED IN -> PROCESS MAIN UI
        // ==========================================
        if (confirmPopup && confirmPopup->getIsOpen()) {
            if (event.type == sf::Event::MouseMoved) confirmPopup->handleMouseMove(mousePos);
            else if (event.type == sf::Event::MouseButtonPressed) confirmPopup->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            else if (event.type == sf::Event::MouseButtonReleased) confirmPopup->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            continue;
        }

        if (showAgeInputDialog) {
            if (event.type == sf::Event::MouseButtonPressed) {
                if (inputNewAgeRating) inputNewAgeRating->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                if (btnCancelNewAge) btnCancelNewAge->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                if (btnSaveNewAge) btnSaveNewAge->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseButtonReleased) {
                if (btnCancelNewAge) btnCancelNewAge->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                if (btnSaveNewAge) btnSaveNewAge->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseMoved) {
                if (btnCancelNewAge) btnCancelNewAge->handleMouseMove(mousePos);
                if (btnSaveNewAge) btnSaveNewAge->handleMouseMove(mousePos);
            } else if (event.type == sf::Event::TextEntered) {
                if (inputNewAgeRating) inputNewAgeRating->handleTextEntered(event.text.unicode);
            }
            continue;
        }

        // Dropdowns top priority
        bool capturedByDropdown = false;
        if (currentTab == ActiveTab::SeatBooking) {
            std::vector<DropdownBox*> posDrops = {
                posDateDropdown.get(),
                posMovieDropdown.get(),
                posShowtimeDropdown.get(),
                posFnbDropdown.get(),
                showtimeDropdown.get()
            };
            for (auto* drp : posDrops) {
                if (drp && drp->getExpanded()) {
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        if (drp->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos)) {
                            capturedByDropdown = true;
                            break;
                        }
                    } else if (event.type == sf::Event::MouseButtonPressed) {
                        capturedByDropdown = drp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (capturedByDropdown) break;
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        capturedByDropdown = drp->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        if (capturedByDropdown) break;
                    } else if (event.type == sf::Event::MouseMoved) {
                        if (drp->handleMouseMove(mousePos)) {
                            capturedByDropdown = true;
                        }
                    }
                }
            }
            if (capturedByDropdown) continue;

            // Mouse wheel vertical scroll for Selected Seats (Card 1) and Selected F&B (Card 2)
            if (event.type == sf::Event::MouseWheelScrolled && !posFnbModalOpen && !posPromoDropdownOpen && !posPointsModalOpen && !posQuickRegModalOpen) {
                float rightStartX = 250.f + 14.f + 948.f + 14.f; // 1226.f
                float rightW = 450.f;
                if (mousePos.x >= rightStartX && mousePos.x <= rightStartX + rightW) {
                    if (mousePos.y >= 74.f && mousePos.y <= 74.f + 166.f) {
                        float maxSeatScroll = std::max(0.f, static_cast<float>(selectedSeatCodes.size()) * 44.f - 92.f);
                        posSeatScrollOffset -= event.mouseWheelScroll.delta * 36.f;
                        if (posSeatScrollOffset < 0.f) posSeatScrollOffset = 0.f;
                        if (posSeatScrollOffset > maxSeatScroll) posSeatScrollOffset = maxSeatScroll;
                        continue;
                    } else if (mousePos.y >= 248.f && mousePos.y <= 248.f + 152.f) {
                        std::vector<std::string> uniqNames;
                        for (const auto& f : posSelectedFnb) {
                            if (std::find(uniqNames.begin(), uniqNames.end(), f.first) == uniqNames.end())
                                uniqNames.push_back(f.first);
                        }
                        float fnbContentH = (uniqNames.size() == 1) ? 54.f : static_cast<float>(uniqNames.size()) * 42.f;
                        float maxFnbScroll = std::max(0.f, fnbContentH - 82.f);
                        posFnbScrollOffset -= event.mouseWheelScroll.delta * 36.f;
                        if (posFnbScrollOffset < 0.f) posFnbScrollOffset = 0.f;
                        if (posFnbScrollOffset > maxFnbScroll) posFnbScrollOffset = maxFnbScroll;
                        continue;
                    }
                }
            }
        }

        if (currentTab == ActiveTab::CRM && crmTierDropdown && crmTierDropdown->getExpanded()) {
            if (event.type == sf::Event::MouseWheelScrolled) {
                capturedByDropdown = crmTierDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
            } else if (event.type == sf::Event::MouseButtonPressed) {
                capturedByDropdown = crmTierDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseButtonReleased) {
                capturedByDropdown = crmTierDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseMoved) {
                capturedByDropdown = crmTierDropdown->handleMouseMove(mousePos);
            }
            if (capturedByDropdown) continue;
        }

        if (currentTab == ActiveTab::Movies) {
            std::vector<DropdownBox*> allMovieDrops = {
                movieAgeFilterDropdown.get(),
                movieFormAgeDropdown.get()
            };
            for (auto* drp : allMovieDrops) {
                if (drp && drp->getExpanded()) {
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        if (drp->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos)) {
                            capturedByDropdown = true;
                            break;
                        }
                    } else if (event.type == sf::Event::MouseButtonPressed) {
                        capturedByDropdown = drp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (capturedByDropdown) break;
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        capturedByDropdown = drp->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        if (capturedByDropdown) break;
                    } else if (event.type == sf::Event::MouseMoved) {
                        if (drp->handleMouseMove(mousePos)) {
                            capturedByDropdown = true;
                        }
                    }
                }
            }
            if (capturedByDropdown) continue;
        }

        if (currentTab == ActiveTab::Showtimes) {
            std::vector<DropdownBox*> allStDrops = {
                stMovieFilterDropdown.get(),
                stDateDropdown.get(),
                stRoomDropdown.get(),
                stMovieDropdown.get(),
                stRoomFormDropdown.get()
            };
            for (auto* drp : allStDrops) {
                if (drp && drp->getExpanded()) {
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        if (drp->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos)) {
                            capturedByDropdown = true;
                            break;
                        }
                    } else if (event.type == sf::Event::MouseButtonPressed) {
                        capturedByDropdown = drp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (capturedByDropdown) break;
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        capturedByDropdown = drp->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        if (capturedByDropdown) break;
                    } else if (event.type == sf::Event::MouseMoved) {
                        if (drp->handleMouseMove(mousePos)) {
                            capturedByDropdown = true;
                        }
                    }
                }
            }
            if (capturedByDropdown) continue;
        }

        if (currentTab == ActiveTab::Rooms) {
            std::vector<DropdownBox*> allRoomDrops = {
                roomStatusDropdown.get(),
                roomFilterDropdown.get()
            };
            for (auto* drp : allRoomDrops) {
                if (drp && drp->getExpanded()) {
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        capturedByDropdown = drp->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    } else if (event.type == sf::Event::MouseButtonPressed) {
                        capturedByDropdown = drp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        capturedByDropdown = drp->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseMoved) {
                        capturedByDropdown = drp->handleMouseMove(mousePos);
                    }
                    if (capturedByDropdown) break;
                }
            }
            if (capturedByDropdown) continue;
        }
        if (currentTab == ActiveTab::Seats && seatSubTab == 0) {
            auto captureSeatDrp = [&](std::unique_ptr<DropdownBox>& drp) {
                if (!drp || !drp->getExpanded()) return false;
                if (event.type == sf::Event::MouseWheelScrolled) {
                    return drp->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                } else if (event.type == sf::Event::MouseButtonPressed) {
                    return drp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                } else if (event.type == sf::Event::MouseButtonReleased) {
                    return drp->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                } else if (event.type == sf::Event::MouseMoved) {
                    return drp->handleMouseMove(mousePos);
                }
                return false;
            };
            if (seatSubTab == 0) {
                if (captureSeatDrp(seatRoomDropdown)) continue;
                if (captureSeatDrp(seatBatchTypeDropdown)) continue;
            } else if (seatSubTab == 1) {
                if (captureSeatDrp(seatTypeFilterDropdown)) continue;
            }
        }
        if (currentTab == ActiveTab::Promotions && promoScopeDropdown && promoScopeDropdown->getExpanded()) {
            if (event.type == sf::Event::MouseWheelScrolled) {
                capturedByDropdown = promoScopeDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
            } else if (event.type == sf::Event::MouseButtonPressed) {
                capturedByDropdown = promoScopeDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseButtonReleased) {
                capturedByDropdown = promoScopeDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseMoved) {
                capturedByDropdown = promoScopeDropdown->handleMouseMove(mousePos);
            }
            if (capturedByDropdown) continue;
        }
        if (currentTab == ActiveTab::Staff && staffGenderDropdown && staffGenderDropdown->getExpanded()) {
            if (event.type == sf::Event::MouseWheelScrolled) {
                capturedByDropdown = staffGenderDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
            } else if (event.type == sf::Event::MouseButtonPressed) {
                capturedByDropdown = staffGenderDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseButtonReleased) {
                capturedByDropdown = staffGenderDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseMoved) {
                capturedByDropdown = staffGenderDropdown->handleMouseMove(mousePos);
            }
            if (capturedByDropdown) continue;
        }
        if (currentTab == ActiveTab::Accounts && accountRoleDropdown && accountRoleDropdown->getExpanded()) {
            if (event.type == sf::Event::MouseWheelScrolled) {
                capturedByDropdown = accountRoleDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
            } else if (event.type == sf::Event::MouseButtonPressed) {
                capturedByDropdown = accountRoleDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseButtonReleased) {
                capturedByDropdown = accountRoleDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            } else if (event.type == sf::Event::MouseMoved) {
                capturedByDropdown = accountRoleDropdown->handleMouseMove(mousePos);
            }
            if (capturedByDropdown) continue;
        }
        if (currentTab == ActiveTab::SystemLogs) {
            auto checkLogDrop = [&](std::unique_ptr<DropdownBox>& drop) {
                if (drop && drop->getExpanded()) {
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        capturedByDropdown = drop->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    } else if (event.type == sf::Event::MouseButtonPressed) {
                        capturedByDropdown = drop->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        capturedByDropdown = drop->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseMoved) {
                        capturedByDropdown = drop->handleMouseMove(mousePos);
                    }
                }
            };
            checkLogDrop(auditUserDropdown);
            if (!capturedByDropdown) checkLogDrop(auditRoleDropdown);
            if (!capturedByDropdown) checkLogDrop(auditActionDropdown);
            if (!capturedByDropdown) checkLogDrop(auditPageSizeDropdown);
            if (capturedByDropdown) continue;
        }
        if (currentTab == ActiveTab::Reports) {
            auto checkReportDrop = [&](std::unique_ptr<DropdownBox>& drop) {
                if (drop && drop->getExpanded()) {
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        capturedByDropdown = drop->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    } else if (event.type == sf::Event::MouseButtonPressed) {
                        capturedByDropdown = drop->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        capturedByDropdown = drop->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseMoved) {
                        capturedByDropdown = drop->handleMouseMove(mousePos);
                    }
                }
            };
            checkReportDrop(reportDateModeDropdown);
            if (!capturedByDropdown) checkReportDrop(reportShiftDropdown);
            if (!capturedByDropdown) checkReportDrop(reportCashierDropdown);
            if (!capturedByDropdown) checkReportDrop(reportPaymentDropdown);
            if (capturedByDropdown) continue;
        }
        if (currentTab == ActiveTab::ShiftReport && (currentUserRole == "Admin" || currentUserRole == "Khách") && !adminShowHistorySubView) {
            if (adminNextCashierDropdown && adminNextCashierDropdown->getExpanded()) {
                if (event.type == sf::Event::MouseWheelScrolled) {
                    capturedByDropdown = adminNextCashierDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                } else if (event.type == sf::Event::MouseButtonPressed) {
                    capturedByDropdown = adminNextCashierDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                } else if (event.type == sf::Event::MouseButtonReleased) {
                    capturedByDropdown = adminNextCashierDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                } else if (event.type == sf::Event::MouseMoved) {
                    capturedByDropdown = adminNextCashierDropdown->handleMouseMove(mousePos);
                }
                if (capturedByDropdown) continue;
            }
        }
        if (currentTab == ActiveTab::Concessions && fnbFormLoai == "Combo") {
            auto checkFnbDrop = [&](std::unique_ptr<DropdownBox>& drop) {
                if (drop && drop->getExpanded()) {
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        capturedByDropdown = drop->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    } else if (event.type == sf::Event::MouseButtonPressed) {
                        capturedByDropdown = drop->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        capturedByDropdown = drop->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseMoved) {
                        capturedByDropdown = drop->handleMouseMove(mousePos);
                    }
                }
            };
            checkFnbDrop(comboItem1Dropdown);
            if (!capturedByDropdown) checkFnbDrop(comboItem2Dropdown);
            if (capturedByDropdown) continue;
        }


        // Search Bar Events
        if (searchBar) {
            if (event.type == sf::Event::MouseButtonPressed) searchBar->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            else if (event.type == sf::Event::TextEntered) searchBar->handleTextEntered(event.text.unicode);
        }

        // Navigation Sidebar Buttons & Logout Button
        if (event.type == sf::Event::MouseMoved) {
            for (auto& btn : navButtons) btn->handleMouseMove(mousePos);
            if (btnLogout) btnLogout->handleMouseMove(mousePos);
        } else if (event.type == sf::Event::MouseButtonPressed) {
            for (auto& btn : navButtons) btn->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            if (btnLogout) btnLogout->handleMouseButtonPressed(event.mouseButton.button, mousePos);
        } else if (event.type == sf::Event::MouseButtonReleased) {
            for (auto& btn : navButtons) btn->handleMouseButtonReleased(event.mouseButton.button, mousePos);
            if (btnLogout) btnLogout->handleMouseButtonReleased(event.mouseButton.button, mousePos);
        }

        // Helper lambda for button events
        auto handleBtn = [&](std::unique_ptr<RoundRectButton>& b) {
            if (!b) return;
            if (event.type == sf::Event::MouseMoved) b->handleMouseMove(mousePos);
            else if (event.type == sf::Event::MouseButtonPressed) b->handleMouseButtonPressed(event.mouseButton.button, mousePos);
            else if (event.type == sf::Event::MouseButtonReleased) b->handleMouseButtonReleased(event.mouseButton.button, mousePos);
        };

        // Enter / Tab navigation across all form input fields
        static bool skipNextReturnText = false;
        if (event.type == sf::Event::TextEntered && (event.text.unicode == 13 || event.text.unicode == 10) && skipNextReturnText) {
            skipNextReturnText = false;
            continue;
        }
        if (event.type == sf::Event::KeyPressed &&
            (event.key.code == sf::Keyboard::Return || event.key.code == sf::Keyboard::Enter || event.key.code == sf::Keyboard::Tab)) {
            std::vector<UIInputBox*> chain;
            switch (currentTab) {
                case ActiveTab::Movies:
                    if (movieSubTab == 0) {
                        if (selectedMovieRowIdx >= 0) {
                            chain = {inputMovieId.get(), inputMovieTitle.get(), inputMovieDuration.get(),
                                     inputMovieReleaseDate.get(), inputMovieEndDate.get(),
                                     inputMovieGenre.get(), inputMoviePoster.get(), inputMovieDesc.get()};
                        } else {
                            chain = {inputMovieTitle.get(), inputMovieDuration.get(),
                                     inputMovieReleaseDate.get(), inputMovieEndDate.get(),
                                     inputMovieGenre.get(), inputMoviePoster.get(), inputMovieDesc.get()};
                        }
                    } else {
                        chain = {inputGenreId.get(), inputGenreName.get()};
                    }
                    break;
                case ActiveTab::SeatBooking:
                    chain = {inputPosMemberPhone.get(), inputPosVoucher.get(), inputPosCashGiven.get()};
                    break;
                case ActiveTab::CRM:
                    chain = {inputCrmName.get(), inputCrmPhone.get(), inputCrmEmail.get()};
                    break;
                case ActiveTab::ShiftReport:
                    chain = {inputShiftActualCash.get(), inputAdminManagerPin.get()};
                    break;
                case ActiveTab::Concessions:
                    chain = {inputFnbImage.get(), inputFnbId.get(), inputFnbName.get(), inputFnbPrice.get()};
                    break;
                case ActiveTab::Rooms:
                    chain = {inputRoomUUID.get(), inputRoomName.get(), inputRoomCapacity.get()};
                    break;
                case ActiveTab::Seats:
                    if (seatSubTab == 0) {
                        chain = {inputSeatBatchRows.get(), inputSeatBatchCols.get()};
                    } else {
                        chain = {inputSeatTypeName.get(), inputSeatTypePrice.get(), inputSeatTypeDesc.get()};
                    }
                    break;
                case ActiveTab::Showtimes:
                    chain = {inputStDate.get(), inputStTime.get()};
                    break;
                case ActiveTab::Promotions:
                    chain = {inputPromoId.get(), inputPromoName.get(), inputPromoCode.get(),
                             inputPromoPercent.get(), inputPromoMaxDiscount.get(),
                             inputPromoStartDate.get(), inputPromoEndDate.get()};
                    break;
                case ActiveTab::Staff:
                    chain = {inputStaffId.get(), inputStaffName.get(), inputStaffPhone.get(),
                             inputStaffBirthDate.get(), inputStaffCCCD.get(), inputStaffEmail.get()};
                    break;
                case ActiveTab::Accounts:
                    chain = {inputAccountEmployeeId.get(), inputAccountFullName.get(),
                             inputAccountUsername.get(), inputAccountPassword.get()};
                    break;
                case ActiveTab::Reports:
                    chain = {inputReportStartDate.get(), inputReportEndDate.get(), reportSearchInput.get()};
                    break;
                case ActiveTab::SystemLogs:
                    chain = {auditSearchInput.get()};
                    break;
                default:
                    break;
            }
            chain.erase(std::remove(chain.begin(), chain.end(), nullptr), chain.end());
            bool advanced = false;
            for (size_t fi = 0; fi < chain.size(); ++fi) {
                if (chain[fi]->getFocused()) {
                    bool isReturnKey = (event.key.code == sf::Keyboard::Return || event.key.code == sf::Keyboard::Enter);
                    if (isReturnKey && chain[fi]->isActuallyMultiLine()) {
                        break; // Keep Enter for newlines in multi-line fields
                    }
                    if (chain.size() > 1) {
                        chain[fi]->setFocused(false);
                        chain[(fi + 1) % chain.size()]->setFocused(true);
                        advanced = true;
                    }
                    break;
                }
            }
            if (advanced) {
                if (event.key.code == sf::Keyboard::Return || event.key.code == sf::Keyboard::Enter) {
                    skipNextReturnText = true;
                }
                continue;
            }
        }

        // Active View specific events
        switch (currentTab) {
            case ActiveTab::Dashboard:
                if (dashboardSlider) {
                    if (event.type == sf::Event::MouseMoved) dashboardSlider->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonPressed) dashboardSlider->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) dashboardSlider->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                }
                break;

            case ActiveTab::Movies:
                if (movieSubTab == 0 && movieAddMode && event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
                    exitMovieAddMode();
                    break;
                }

                handleBtn(btnSubTabMovies);
                handleBtn(btnSubTabGenres);

                if (movieSubTab == 0) {
                    handleBtn(btnQuickAddMovie);
                    if (movieSearchInput) {
                        if (event.type == sf::Event::MouseButtonPressed) {
                            movieSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        } else if (event.type == sf::Event::TextEntered) {
                            movieSearchInput->handleTextEntered(event.text.unicode);

                            // Lọc danh sách phim theo từ khóa mới
                            std::string q = movieSearchInput->getText();
                            std::transform(q.begin(), q.end(), q.begin(), ::tolower);

                            std::vector<int> matched;
                            for (size_t i = 0; i < movieList.size(); ++i) {
                                std::string pName = movieList[i].getTenPhim();
                                std::string pCode = movieList[i].getMaPhim();
                                std::string pGenre = db.layTheLoaiCuaPhim(pCode);
                                int pAge = movieList[i].getNhanDoTuoi();

                                if (!movieAgeFilter.empty()) {
                                    if (movieAgeFilter == "P") {
                                        if (pAge > 0) continue;
                                    } else if (movieAgeFilter == "K") {
                                        if (pAge > 12) continue;
                                    } else {
                                        int targetAge = 0;
                                        for (char c : movieAgeFilter) if (c >= '0' && c <= '9') targetAge = targetAge * 10 + (c - '0');
                                        if (targetAge > 0 && pAge != targetAge) continue;
                                    }
                                }

                                if (!q.empty()) {
                                    std::string pNameLower = pName;
                                    std::string pCodeLower = pCode;
                                    std::string pGenreLower = pGenre;
                                    std::transform(pNameLower.begin(), pNameLower.end(), pNameLower.begin(), ::tolower);
                                    std::transform(pCodeLower.begin(), pCodeLower.end(), pCodeLower.begin(), ::tolower);
                                    std::transform(pGenreLower.begin(), pGenreLower.end(), pGenreLower.begin(), ::tolower);
                                    if (pNameLower.find(q) == std::string::npos &&
                                        pCodeLower.find(q) == std::string::npos &&
                                        pGenreLower.find(q) == std::string::npos) {
                                        continue;
                                    }
                                }
                                matched.push_back(static_cast<int>(i));
                            }

                            movieCurrentPage = 0;
                            showMovieSpotlight = false;
                            spotlightMovieIdx = -1;
                            if (matched.empty()) {
                                showMovieSpotlight = false;
                                spotlightMovieIdx = -1;
                            } else {
                                // Typing in movieSearchInput only filters the table, does NOT overwrite movie form inputs
                            }
                        }
                    }
                    if (inputMovieId && selectedMovieRowIdx >= 0) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieId->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMovieId->handleTextEntered(event.text.unicode);
                    }
                    if (inputMovieTitle) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieTitle->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMovieTitle->handleTextEntered(event.text.unicode);
                    }
                    if (inputMovieDuration) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieDuration->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMovieDuration->handleTextEntered(event.text.unicode);
                    }
                    if (inputMovieReleaseDate) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieReleaseDate->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMovieReleaseDate->handleTextEntered(event.text.unicode);
                    }
                    if (inputMovieEndDate) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieEndDate->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMovieEndDate->handleTextEntered(event.text.unicode);
                    }
                    if (inputMovieAgeRating) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieAgeRating->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMovieAgeRating->handleTextEntered(event.text.unicode);
                    }
                    if (inputMovieGenre) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieGenre->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMovieGenre->handleTextEntered(event.text.unicode);
                    }
                    if (inputMoviePoster) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMoviePoster->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputMoviePoster->handleTextEntered(event.text.unicode);
                    }
                    if (inputMovieDesc) {
                        if (event.type == sf::Event::MouseButtonPressed) inputMovieDesc->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::MouseMoved) inputMovieDesc->handleMouseMove(mousePos);
                        else if (event.type == sf::Event::MouseButtonReleased) inputMovieDesc->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::KeyPressed) inputMovieDesc->handleKeyPressed(event.key);
                        else if (event.type == sf::Event::TextEntered) inputMovieDesc->handleTextEntered(event.text.unicode);
                    }
                    handleBtn(btnSelectGenre);
                    handleBtn(btnMovieCreate);
                    if (movieAddMode) {
                        handleBtn(btnMovieAddClose);
                    } else {
                        handleBtn(btnMovieUpdate);
                        handleBtn(btnMovieDelete);
                        handleBtn(btnMovieClear);
                    }

                    if (event.type == sf::Event::MouseMoved) {
                        if (movieAgeFilterDropdown) movieAgeFilterDropdown->handleMouseMove(mousePos);
                        if (movieFormAgeDropdown) movieFormAgeDropdown->handleMouseMove(mousePos);
                    } else if (event.type == sf::Event::MouseWheelScrolled) {
                        bool handledDescScroll = (inputMovieDesc && inputMovieDesc->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos));
                        if (!handledDescScroll) {
                            if (movieAgeFilterDropdown) movieAgeFilterDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                            if (movieFormAgeDropdown) movieFormAgeDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                        }
                    }

                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float leftColX = sidebarWidth + 24.f;
                        float leftColW = 928.f;
                        float rightColX = sidebarWidth + 968.f;
                        float rightColW = 486.f;
                        float inputX = rightColX + 136.f;

                        // 1. Age Filter Dropdown & Form Age Dropdown
                        auto handleMovieDrop = [&](std::unique_ptr<DropdownBox>& drp) {
                            if (!drp) return;
                            if (drp->containsMain(mousePos)) {
                                if (movieAgeFilterDropdown && movieAgeFilterDropdown.get() != drp.get()) movieAgeFilterDropdown->setExpanded(false);
                                if (movieFormAgeDropdown && movieFormAgeDropdown.get() != drp.get()) movieFormAgeDropdown->setExpanded(false);
                                drp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                            }
                        };
                        handleMovieDrop(movieAgeFilterDropdown);
                        handleMovieDrop(movieFormAgeDropdown);

                        // 3. POS Toggle Switch inside Right Form (y = 736.f .. 784.f)
                        if (mousePos.x >= rightColX + 20.f && mousePos.x <= rightColX + rightColW - 20.f &&
                            mousePos.y >= 736.f && mousePos.y <= 784.f) {
                            moviePosActive = !moviePosActive;
                        }

                        // 4. Movie Table: Filtered indices helper
                        std::string query = movieSearchInput ? movieSearchInput->getText() : "";
                        std::transform(query.begin(), query.end(), query.begin(), ::tolower);

                        std::vector<int> filteredMovieIndices;
                        for (size_t i = 0; i < movieList.size(); ++i) {
                            std::string pName = movieList[i].getTenPhim();
                            std::string pCode = movieList[i].getMaPhim();
                            std::string pGenre = db.layTheLoaiCuaPhim(pCode);
                            int pAge = movieList[i].getNhanDoTuoi();

                            if (!movieAgeFilter.empty()) {
                                if (movieAgeFilter == "P") {
                                    if (pAge > 0) continue;
                                } else if (movieAgeFilter == "K") {
                                    if (pAge > 12) continue;
                                } else {
                                    int targetAge = 0;
                                    for (char c : movieAgeFilter) if (c >= '0' && c <= '9') targetAge = targetAge * 10 + (c - '0');
                                    if (targetAge > 0 && pAge != targetAge) continue;
                                }
                            }
                        }

                        // Re-filter with search query
                        filteredMovieIndices.clear();
                        for (size_t i = 0; i < movieList.size(); ++i) {
                            std::string pName = movieList[i].getTenPhim();
                            std::string pCode = movieList[i].getMaPhim();
                            std::string pGenre = db.layTheLoaiCuaPhim(pCode);
                            int pAge = movieList[i].getNhanDoTuoi();

                            if (!movieAgeFilter.empty()) {
                                if (movieAgeFilter == "P") {
                                    if (pAge > 0) continue;
                                } else if (movieAgeFilter == "K") {
                                    if (pAge > 12) continue;
                                } else {
                                    int targetAge = 0;
                                    for (char c : movieAgeFilter) if (c >= '0' && c <= '9') targetAge = targetAge * 10 + (c - '0');
                                    if (targetAge > 0 && pAge != targetAge) continue;
                                }
                            }

                            if (!query.empty()) {
                                std::string pNameLower = pName;
                                std::string pCodeLower = pCode;
                                std::string pGenreLower = pGenre;
                                std::transform(pNameLower.begin(), pNameLower.end(), pNameLower.begin(), ::tolower);
                                std::transform(pCodeLower.begin(), pCodeLower.end(), pCodeLower.begin(), ::tolower);
                                std::transform(pGenreLower.begin(), pGenreLower.end(), pGenreLower.begin(), ::tolower);
                                if (pNameLower.find(query) == std::string::npos &&
                                    pCodeLower.find(query) == std::string::npos &&
                                    pGenreLower.find(query) == std::string::npos) {
                                    continue;
                                }
                            }
                            filteredMovieIndices.push_back(static_cast<int>(i));
                        }

                        int totalFiltered = static_cast<int>(filteredMovieIndices.size());
                        int pageSize = showMovieSpotlight ? 2 : 5;
                        int totalMoviePages = std::max(1, (totalFiltered + pageSize - 1) / pageSize);
                        if (movieCurrentPage >= totalMoviePages) movieCurrentPage = totalMoviePages - 1;
                        if (movieCurrentPage < 0) movieCurrentPage = 0;

                        auto syncMovieFormByIdx = [this](int targetIdx) {
                            if (targetIdx >= 0 && targetIdx < static_cast<int>(movieList.size())) {
                                movieAddMode = false;
                                selectedMovieRowIdx = targetIdx;
                                if (inputMovieId) {
                                    inputMovieId->setEnabled(true);
                                    inputMovieId->setText(movieList[targetIdx].getMaPhim());
                                }
                                if (inputMovieTitle) inputMovieTitle->setText(movieList[targetIdx].getTenPhim());
                                if (inputMovieDuration) inputMovieDuration->setText(std::to_string(movieList[targetIdx].getThoiLuong()));
                                if (inputMovieReleaseDate) inputMovieReleaseDate->setText(movieList[targetIdx].getNgayKhoiChieu());
                                if (inputMovieEndDate) inputMovieEndDate->setText(movieList[targetIdx].getNgayKetThuc());
                                int ageVal = movieList[targetIdx].getNhanDoTuoi();
                                std::string codeVal = (ageVal <= 0) ? "P" : ("T" + std::to_string(ageVal));
                                if (inputMovieAgeRating) inputMovieAgeRating->setText(codeVal);
                                syncMovieFormAgeDropdown(codeVal);
                                if (inputMovieGenre) inputMovieGenre->setText(db.layTheLoaiCuaPhim(movieList[targetIdx].getMaPhim()));
                                std::string pPath = movieList[targetIdx].getPoster();
                                if (pPath.empty() || pPath == "assets/posters/poster_default.jpg") {
                                    pPath = "assets/posters/" + movieList[targetIdx].getMaPhim() + ".jpg";
                                }
                                if (inputMoviePoster) inputMoviePoster->setText(pPath);
                                if (inputMovieDesc) inputMovieDesc->setText(movieList[targetIdx].getMoTa());
                            }
                        };

                        // 4.1 Footer Pagination clicks
                        float footerY = 162.f + 786.f - 42.f; // 906.f
                        if (mousePos.y >= footerY && mousePos.y <= footerY + 32.f &&
                            mousePos.x >= leftColX + leftColW - 260.f && mousePos.x <= leftColX + leftColW - 16.f) {
                            float pageBtnEndX = leftColX + leftColW - 20.f;
                            float pNextW = 50.f;
                            float pNextX = pageBtnEndX - pNextW;
                            if (mousePos.x >= pNextX && mousePos.x <= pNextX + pNextW) {
                                if (movieCurrentPage < totalMoviePages - 1) {
                                    movieCurrentPage++;
                                    int newStart = movieCurrentPage * pageSize;
                                    if (newStart < totalFiltered) {
                                        if (showMovieSpotlight) {
                                            spotlightMovieIdx = filteredMovieIndices[newStart];
                                            selectedMovieRowIdx = spotlightMovieIdx;
                                        }
                                        syncMovieFormByIdx(filteredMovieIndices[newStart]);
                                    }
                                }
                            } else {
                                float curNumX = pNextX - 8.f;
                                bool clickedNum = false;
                                for (int p = std::min(totalMoviePages - 1, 4); p >= 0; --p) {
                                    float pNumW = 28.f;
                                    curNumX -= pNumW;
                                    if (mousePos.x >= curNumX && mousePos.x <= curNumX + pNumW) {
                                        movieCurrentPage = p;
                                        int newStart = movieCurrentPage * pageSize;
                                        if (newStart < totalFiltered) {
                                            if (showMovieSpotlight) {
                                                spotlightMovieIdx = filteredMovieIndices[newStart];
                                                selectedMovieRowIdx = spotlightMovieIdx;
                                            }
                                            syncMovieFormByIdx(filteredMovieIndices[newStart]);
                                        }
                                        clickedNum = true;
                                        break;
                                    }
                                    curNumX -= 4.f;
                                }
                                if (!clickedNum) {
                                    float pPrevW = 54.f;
                                    float pPrevX = curNumX - pPrevW;
                                    if (mousePos.x >= pPrevX && mousePos.x <= pPrevX + pPrevW) {
                                        if (movieCurrentPage > 0) {
                                            movieCurrentPage--;
                                            int newStart = movieCurrentPage * pageSize;
                                            if (newStart < totalFiltered) {
                                                if (showMovieSpotlight) {
                                                    spotlightMovieIdx = filteredMovieIndices[newStart];
                                                    selectedMovieRowIdx = spotlightMovieIdx;
                                                }
                                                syncMovieFormByIdx(filteredMovieIndices[newStart]);
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // 4.2 Close Spotlight Button Click (when Spotlight is open)
                        if (showMovieSpotlight) {
                            float spotlightX = leftColX + 16.f;
                            float spotlightW = leftColW - 32.f;
                            int visibleSpotRows = std::max(0, std::min(pageSize, totalFiltered - movieCurrentPage * pageSize));
                            float spotlightY = 162.f + 64.f + 42.f + static_cast<float>(visibleSpotRows) * 104.f + 8.f;
                            float closeBtnW = 145.f;
                            float closeBtnH = 28.f;
                            float closeBtnX = spotlightX + spotlightW - closeBtnW - 10.f;
                            float closeBtnY = spotlightY + 4.f;

                            if (mousePos.x >= closeBtnX && mousePos.x <= closeBtnX + closeBtnW &&
                                mousePos.y >= closeBtnY && mousePos.y <= closeBtnY + closeBtnH) {
                                showMovieSpotlight = false;
                                spotlightMovieIdx = -1;
                                int curPos = 0;
                                for (int i = 0; i < totalFiltered; ++i) {
                                    if (filteredMovieIndices[i] == selectedMovieRowIdx) {
                                        curPos = i;
                                        break;
                                    }
                                }
                                movieCurrentPage = curPos / 5;
                            }
                        }

                        // 4.3 Row selection & Action Icon clicks in Movie Table (rowH = 104.f, 2 rows in Spotlight mode, 5 rows normal)
                        float rowStartY = 162.f + 64.f + 42.f; // 268.f
                        float rowH = 104.f;
                        if (mousePos.x >= leftColX + 16.f && mousePos.x <= leftColX + leftColW - 16.f &&
                            mousePos.y >= rowStartY && mousePos.y <= rowStartY + static_cast<float>(pageSize) * rowH) {
                            int clickedVisualRow = static_cast<int>((mousePos.y - rowStartY) / rowH);
                            if (clickedVisualRow >= 0 && clickedVisualRow < pageSize) {
                                int actualIdx = movieCurrentPage * pageSize + clickedVisualRow;
                                int targetIdx = -1;
                                if (actualIdx >= 0 && actualIdx < totalFiltered) {
                                    targetIdx = filteredMovieIndices[actualIdx];
                                }

                                if (targetIdx >= 0 && targetIdx < static_cast<int>(movieList.size())) {
                                    bool clickedEditIcon = (mousePos.x >= leftColX + 844.f && mousePos.x <= leftColX + 874.f);
                                    bool clickedDeleteIcon = (mousePos.x >= leftColX + 876.f && mousePos.x <= leftColX + 908.f);

                                    bool hasFormChanges = false;
                                    if (selectedMovieRowIdx == targetIdx) {
                                        std::string curId = movieList[targetIdx].getMaPhim();
                                        int ageVal = movieList[targetIdx].getNhanDoTuoi();
                                        std::string curAgeStr = (ageVal <= 0) ? "P" : ("T" + std::to_string(ageVal));
                                        std::string curGenre = db.layTheLoaiCuaPhim(curId);
                                        std::string curPoster = movieList[targetIdx].getPoster();
                                        if (curPoster.empty() || curPoster == "assets/posters/poster_default.jpg") {
                                            curPoster = "assets/posters/" + curId + ".jpg";
                                        }
                                        if (inputMovieTitle && inputMovieTitle->getText() != movieList[targetIdx].getTenPhim()) hasFormChanges = true;
                                        if (inputMovieDuration && inputMovieDuration->getText() != std::to_string(movieList[targetIdx].getThoiLuong())) hasFormChanges = true;
                                        if (inputMovieReleaseDate && DateFormat::normalizeDate(inputMovieReleaseDate->getText()) != DateFormat::normalizeDate(movieList[targetIdx].getNgayKhoiChieu())) hasFormChanges = true;
                                        if (inputMovieEndDate && DateFormat::normalizeDate(inputMovieEndDate->getText()) != DateFormat::normalizeDate(movieList[targetIdx].getNgayKetThuc())) hasFormChanges = true;
                                        if (inputMovieAgeRating && inputMovieAgeRating->getText() != curAgeStr) hasFormChanges = true;
                                        if (inputMovieGenre && inputMovieGenre->getText() != curGenre) hasFormChanges = true;
                                        if (inputMoviePoster && inputMoviePoster->getText() != curPoster) hasFormChanges = true;
                                        if (inputMovieDesc && inputMovieDesc->getText() != movieList[targetIdx].getMoTa()) hasFormChanges = true;
                                    }

                                    // Only trigger backend update when clicking Pencil Edit icon if the user has already edited the form
                                    if (clickedEditIcon && selectedMovieRowIdx == targetIdx && hasFormChanges && btnMovieUpdate) {
                                        btnMovieUpdate->triggerClick();
                                    } else if (clickedEditIcon) {
                                        selectedMovieRowIdx = targetIdx;
                                        syncMovieFormByIdx(targetIdx);
                                        if (inputMovieTitle) inputMovieTitle->setFocused(true);
                                    } else if (clickedDeleteIcon && btnMovieDelete) {
                                        selectedMovieRowIdx = targetIdx;
                                        syncMovieFormByIdx(targetIdx);
                                        btnMovieDelete->triggerClick();
                                    } else {
                                        // Click on the movie row itself: Toggle Spotlight!
                                        if (showMovieSpotlight && targetIdx == spotlightMovieIdx) {
                                            // Clicked again on the same movie -> TURN OFF spotlight!
                                            showMovieSpotlight = false;
                                            spotlightMovieIdx = -1;
                                            movieCurrentPage = actualIdx / 5;
                                        } else if (showMovieSpotlight && targetIdx != spotlightMovieIdx) {
                                            // Clicked on a different movie while spotlight is open -> Switch spotlight to it
                                            spotlightMovieIdx = targetIdx;
                                            selectedMovieRowIdx = targetIdx;
                                            syncMovieFormByIdx(targetIdx);
                                        } else {
                                            // Normal mode: Clicked on a movie -> TURN ON spotlight!
                                            showMovieSpotlight = true;
                                            spotlightMovieIdx = targetIdx;
                                            selectedMovieRowIdx = targetIdx;
                                            syncMovieFormByIdx(targetIdx);
                                            movieCurrentPage = actualIdx / 2;
                                        }
                                    }
                                }
                            }
                        }
                    }
                } else {
                    if (genreSearchInput) {
                        if (event.type == sf::Event::MouseButtonPressed) genreSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) genreSearchInput->handleTextEntered(event.text.unicode);
                    }
                    if (inputGenreName) {
                        if (event.type == sf::Event::MouseButtonPressed) inputGenreName->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputGenreName->handleTextEntered(event.text.unicode);
                    }
                    handleBtn(btnExportGenres);
                    handleBtn(btnQuickAddGenre);
                    handleBtn(btnGenreCreate);
                    handleBtn(btnGenreDelete);
                    handleBtn(btnGenreUpdate);
                    handleBtn(btnGenreClear);

                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float leftColX = sidebarWidth + 24.f;
                        float leftColW = 928.f;
                        float rightColX = sidebarWidth + 968.f;

                        // 1. Sort Toggle button [Mã thể loại ↓↑]
                        if (mousePos.x >= leftColX + leftColW - 140.f && mousePos.x <= leftColX + leftColW - 20.f &&
                            mousePos.y >= 176.f && mousePos.y <= 208.f) {
                            genreSortAsc = !genreSortAsc;
                        }

                        // 2. Color Swatch Selection (5 circles under MÀU SẮC BIỂU THỊ)
                        for (int c = 0; c < 5; ++c) {
                            float cx = rightColX + 42.f + c * 40.f;
                            float cy = 504.f;
                            float dx = mousePos.x - cx;
                            float dy = mousePos.y - cy;
                            if (dx * dx + dy * dy <= 18.f * 18.f) {
                                selectedGenreColorIdx = c;
                                break;
                            }
                        }

                        // 3. Genre Table Row Click (filtered & sorted)
                        float rowStartY = 162.f + 58.f + 40.f;
                        float rowH = 56.f;
                        if (mousePos.x >= leftColX && mousePos.x <= leftColX + leftColW &&
                            mousePos.y >= rowStartY && mousePos.y <= rowStartY + 10 * rowH) {
                            int clickedVisualRow = static_cast<int>((mousePos.y - rowStartY) / rowH);
                            std::string q = genreSearchInput ? genreSearchInput->getText() : "";
                            std::transform(q.begin(), q.end(), q.begin(), ::tolower);

                            std::vector<int> visibleIndices;
                            for (size_t i = 0; i < genreList.size(); ++i) {
                                if (!q.empty()) {
                                    std::string cLow = genreList[i].first;
                                    std::string nLow = genreList[i].second;
                                    std::transform(cLow.begin(), cLow.end(), cLow.begin(), ::tolower);
                                    std::transform(nLow.begin(), nLow.end(), nLow.begin(), ::tolower);
                                    if (cLow.find(q) == std::string::npos && nLow.find(q) == std::string::npos) {
                                        continue;
                                    }
                                }
                                visibleIndices.push_back(static_cast<int>(i));
                            }
                            if (!genreSortAsc) {
                                std::reverse(visibleIndices.begin(), visibleIndices.end());
                            }

                            if (clickedVisualRow >= 0 && clickedVisualRow < static_cast<int>(visibleIndices.size())) {
                                int actualIdx = visibleIndices[clickedVisualRow];
                                selectedGenreRowIdx = actualIdx;
                                std::string gId = genreList[actualIdx].first;
                                inputGenreId->setText(gId);
                                inputGenreName->setText(genreList[actualIdx].second);
                                int colIdx = genreColorMap.count(gId) ? genreColorMap[gId] : actualIdx;
                                selectedGenreColorIdx = colIdx % 5;
                            }
                        }
                    }
                }
                break;

            case ActiveTab::SeatBooking:
                if (posQuickRegModalOpen) {
                    auto handleRegInput = [&](std::unique_ptr<UIInputBox>& box) {
                        if (!box) return;
                        if (event.type == sf::Event::MouseButtonPressed) box->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::MouseMoved) box->handleMouseMove(mousePos);
                        else if (event.type == sf::Event::MouseButtonReleased) box->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) {
                            box->handleTextEntered(event.text.unicode);
                            posQuickRegError.clear();
                        } else if (event.type == sf::Event::KeyPressed) {
                            box->handleKeyPressed(event.key);
                            if (event.key.code == sf::Keyboard::Return) {
                                submitPosQuickRegister();
                            }
                        }
                    };
                    handleRegInput(inputPosQuickRegPhone);
                    handleRegInput(inputPosQuickRegName);
                    handleRegInput(inputPosQuickRegEmail);

                    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
                        posQuickRegModalOpen = false;
                        posQuickRegError.clear();
                    } else if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float qmW = 540.f;
                        float qmH = 460.f;
                        float qmX = (1728.f - qmW) * 0.5f;
                        float qmY = (972.f - qmH) * 0.5f;
                        bool outside = (mousePos.x < qmX || mousePos.x > qmX + qmW || mousePos.y < qmY || mousePos.y > qmY + qmH);
                        bool closeX = (mousePos.x >= qmX + qmW - 50.f && mousePos.x <= qmX + qmW - 20.f && mousePos.y >= qmY + 14.f && mousePos.y <= qmY + 44.f);
                        bool cancelBtn = (mousePos.x >= qmX + qmW - 304.f && mousePos.x <= qmX + qmW - 200.f && mousePos.y >= qmY + qmH - 52.f && mousePos.y <= qmY + qmH - 14.f);
                        bool saveBtn = (mousePos.x >= qmX + qmW - 188.f && mousePos.x <= qmX + qmW - 24.f && mousePos.y >= qmY + qmH - 52.f && mousePos.y <= qmY + qmH - 14.f);
                        if (outside || closeX || cancelBtn) {
                            posQuickRegModalOpen = false;
                            posQuickRegError.clear();
                        } else if (saveBtn) {
                            submitPosQuickRegister();
                        }
                    }
                    break;
                }

                if (posPointsModalOpen) {
                    if (inputPosRedeemPoints) {
                        if (event.type == sf::Event::MouseButtonPressed) inputPosRedeemPoints->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) {
                            if (event.text.unicode == 8 || (event.text.unicode >= '0' && event.text.unicode <= '9')) {
                                inputPosRedeemPoints->handleTextEntered(event.text.unicode);
                            }
                        }
                    }
                    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
                        posPointsModalOpen = false;
                        break;
                    }
                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float pmX = 604.f, pmY = 306.f, pmW = 520.f, pmH = 340.f;
                        double subTotal = posSeatTotal + posFnbTotal;
                        int maxRedeemable = std::min(posMemberPoints, static_cast<int>(subTotal / 100.0));

                        // Outside modal, [×], or "Hủy" -> close without changing order or points
                        if (mousePos.x < pmX || mousePos.x > pmX + pmW || mousePos.y < pmY || mousePos.y > pmY + pmH ||
                            (mousePos.x >= pmX + pmW - 50.f && mousePos.x <= pmX + pmW - 20.f && mousePos.y >= pmY + 14.f && mousePos.y <= pmY + 44.f) ||
                            (mousePos.x >= pmX + pmW - 252.f && mousePos.x <= pmX + pmW - 156.f && mousePos.y >= pmY + pmH - 52.f && mousePos.y <= pmY + pmH - 16.f)) {
                            posPointsModalOpen = false;
                            break;
                        }
                        // Quick "Dùng tối đa"
                        if (mousePos.x >= pmX + pmW - 144.f && mousePos.x <= pmX + pmW - 24.f &&
                            mousePos.y >= pmY + 166.f && mousePos.y <= pmY + 204.f) {
                            if (inputPosRedeemPoints) inputPosRedeemPoints->setText(std::to_string(std::max(0, maxRedeemable)));
                            break;
                        }
                        // "Xác nhận" -> apply redemption to order (actual DB deduction happens ONLY on successful checkout)
                        if (mousePos.x >= pmX + pmW - 144.f && mousePos.x <= pmX + pmW - 24.f &&
                            mousePos.y >= pmY + pmH - 52.f && mousePos.y <= pmY + pmH - 16.f) {
                            std::string raw = inputPosRedeemPoints ? inputPosRedeemPoints->getText() : "";
                            std::string digits;
                            for (char c : raw) if (c >= '0' && c <= '9') digits.push_back(c);
                            int pts = digits.empty() ? 0 : std::stoi(digits);
                            if (pts > maxRedeemable) {
                                if (confirmPopup) {
                                    confirmPopup->show("VƯỢT QUÁ ĐIỂM KHẢ DỤNG", "Số điểm quy đổi tối đa cho đơn hàng này là " + std::to_string(maxRedeemable) + " điểm.", ButtonStyle::Danger, "Đóng", "");
                                }
                                break;
                            }
                            posRedeemedPoints = std::max(0, pts);
                            posPointsModalOpen = false;
                            recalculatePosTotals();
                            break;
                        }
                    }
                    break;
                }

                if (posFnbModalOpen) {
                    if (inputPosFnbSearch) {
                        if (event.type == sf::Event::MouseButtonPressed) inputPosFnbSearch->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) {
                            std::string prev = inputPosFnbSearch->getText();
                            inputPosFnbSearch->handleTextEntered(event.text.unicode);
                            if (inputPosFnbSearch->getText() != prev) posFnbModalScrollOffset = 0;
                        }
                    }
                    if (event.type == sf::Event::KeyPressed) {
                        if (event.key.code == sf::Keyboard::Escape) {
                            posFnbModalOpen = false;
                            break;
                        } else if (event.key.code == sf::Keyboard::Tab && inputPosFnbSearch) {
                            inputPosFnbSearch->setFocused(!inputPosFnbSearch->getFocused());
                            break;
                        }
                    }
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        if (event.mouseWheelScroll.delta < 0) posFnbModalScrollOffset++;
                        else if (event.mouseWheelScroll.delta > 0 && posFnbModalScrollOffset > 0) posFnbModalScrollOffset--;
                        break;
                    }
                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float modX = 524.f, modY = 206.f, modW = 680.f, modH = 560.f;
                        // Outside modal or Close [×] or Done button
                        if (mousePos.x < modX || mousePos.x > modX + modW || mousePos.y < modY || mousePos.y > modY + modH ||
                            (mousePos.x >= modX + modW - 50.f && mousePos.x <= modX + modW - 20.f && mousePos.y >= modY + 14.f && mousePos.y <= modY + 44.f) ||
                            (mousePos.x >= modX + modW - 134.f && mousePos.x <= modX + modW - 24.f && mousePos.y >= modY + modH - 50.f && mousePos.y <= modY + modH - 14.f)) {
                            posFnbModalOpen = false;
                            break;
                        }
                        // Category pills
                        float catX = modX + 24.f;
                        float catY = modY + 108.f;
                        float catW[4] = {84.f, 88.f, 76.f, 80.f};
                        if (mousePos.y >= catY && mousePos.y <= catY + 30.f) {
                            for (int c = 0; c < 4; ++c) {
                                if (mousePos.x >= catX && mousePos.x <= catX + catW[c]) {
                                    posFnbModalCategory = c;
                                    posFnbModalScrollOffset = 0;
                                    break;
                                }
                                catX += catW[c] + 10.f;
                            }
                        }
                        // Item selection clicks (strictly exclude discontinued items on both filter & add)
                        std::string rawQ = inputPosFnbSearch ? inputPosFnbSearch->getText() : "";
                        std::string qNorm = removeVietnameseDiacritics(rawQ);
                        std::vector<const FoodAndBeverage*> filteredFnb;
                        for (const auto& item : fnbList) {
                            std::string st = item.getTrangThaiKinhDoanh();
                            if (st == "NgungBan" || st == "Ngưng bán" || st == "HetHang") continue;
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
                        float listY = modY + 150.f;
                        float rowH = 66.f;
                        int maxVis = 5;
                        int totalFnb = static_cast<int>(filteredFnb.size());
                        for (int i = 0; i < maxVis && (posFnbModalScrollOffset + i) < totalFnb; ++i) {
                            float ry = listY + static_cast<float>(i) * rowH;
                            if (mousePos.x >= modX + 24.f && mousePos.x <= modX + modW - 24.f && mousePos.y >= ry && mousePos.y <= ry + rowH - 6.f) {
                                const FoodAndBeverage* it = filteredFnb[posFnbModalScrollOffset + i];
                                float qtyBoxX = modX + modW - 134.f;
                                // Clicking '-' decreases quantity by 1
                                if (mousePos.x >= qtyBoxX && mousePos.x <= qtyBoxX + 34.f) {
                                    for (auto fit = posSelectedFnb.begin(); fit != posSelectedFnb.end(); ++fit) {
                                        if (fit->first == it->getTenMatHang()) {
                                            posSelectedFnb.erase(fit);
                                            recalculatePosTotals();
                                            break;
                                        }
                                    }
                                    break;
                                }
                                // Clicking '+' (or elsewhere on row) adds 1 after verifying active status
                                std::string curSt = it->getTrangThaiKinhDoanh();
                                if (curSt == "NgungBan" || curSt == "Ngưng bán" || curSt == "HetHang") {
                                    if (confirmPopup) confirmPopup->show("MÓN ĐÃ NGƯNG BÁN", "Món '" + it->getTenMatHang() + "' hiện đã ngưng kinh doanh và không thể thêm vào đơn!", ButtonStyle::Danger, "Đóng", "");
                                    break;
                                }
                                posSelectedFnb.push_back({it->getTenMatHang(), it->getGiaTien()});
                                recalculatePosTotals();
                                break;
                            }
                        }
                    }
                    break;
                }

                if (posPromoDropdownOpen) {
                    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
                        posPromoDropdownOpen = false;
                        break;
                    }
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        if (event.mouseWheelScroll.delta < 0) posPromoScrollOffset++;
                        else if (event.mouseWheelScroll.delta > 0 && posPromoScrollOffset > 0) posPromoScrollOffset--;
                        break;
                    }
                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float popX = 544.f, popY = 236.f, popW = 640.f, popH = 500.f;
                        // Close on outside click, [×] button, or "Đóng" button
                        if (mousePos.x < popX || mousePos.x > popX + popW || mousePos.y < popY || mousePos.y > popY + popH ||
                            (mousePos.x >= popX + popW - 50.f && mousePos.x <= popX + popW - 20.f && mousePos.y >= popY + 14.f && mousePos.y <= popY + 44.f) ||
                            (mousePos.x >= popX + popW - 114.f && mousePos.x <= popX + popW - 24.f && mousePos.y >= popY + popH - 48.f && mousePos.y <= popY + popH - 14.f)) {
                            posPromoDropdownOpen = false;
                            break;
                        }

                        std::time_t tNow = std::time(nullptr);
                        std::tm tmNow = {};
#ifdef _WIN32
                        localtime_s(&tmNow, &tNow);
#else
                        localtime_r(&tNow, &tmNow);
#endif
                        char tBuf[32];
                        std::snprintf(tBuf, sizeof(tBuf), "%02d/%02d/%04d", tmNow.tm_mday, tmNow.tm_mon + 1, tmNow.tm_year + 1900);
                        int todayKey = DateFormat::dateKey(std::string(tBuf));

                        std::vector<std::string> matchingCodes;
                        sqlite3* dbConn = nullptr;
                        if (sqlite3_open("DATA/cinema.db", &dbConn) == SQLITE_OK) {
                            std::string q = "SELECT maCode, ngayBatDau, ngayKetThuc, phamViApDung FROM promotions;";
                            sqlite3_stmt* stmt = nullptr;
                            if (sqlite3_prepare_v2(dbConn, q.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                                while (sqlite3_step(stmt) == SQLITE_ROW) {
                                    const char* cCode = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                                    const char* cStart = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                                    const char* cEnd = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                                    const char* cPv = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
                                    std::string codeStr = cCode ? cCode : "";
                                    std::string startStr = cStart ? cStart : "";
                                    std::string endStr = cEnd ? cEnd : "";
                                    std::string pvStr = cPv ? cPv : "All";
                                    int sKey = DateFormat::dateKey(startStr);
                                    int eKey = DateFormat::dateKey(endStr);
                                    if (sKey > 0 && eKey > 0 && sKey > eKey) continue;
                                    if (sKey > 0 && todayKey < sKey) continue;
                                    if (eKey > 0 && todayKey > eKey) continue;
                                    if (!pvStr.empty() && pvStr != "All" && !posSelectedMovieId.empty() && pvStr != posSelectedMovieId) continue;
                                    matchingCodes.push_back(codeStr);
                                }
                                sqlite3_finalize(stmt);
                            }
                            sqlite3_close(dbConn);
                        }

                        float listY = popY + 68.f;
                        float itemH = 60.f;
                        int maxItems = 6;
                        int totalMatching = static_cast<int>(matchingCodes.size());
                        for (int i = 0; i < maxItems && (posPromoScrollOffset + i) < totalMatching; ++i) {
                            float iy = listY + static_cast<float>(i) * itemH;
                            if (mousePos.x >= popX + 24.f && mousePos.x <= popX + popW - 24.f && mousePos.y >= iy && mousePos.y <= iy + itemH - 8.f) {
                                std::string selCode = matchingCodes[posPromoScrollOffset + i];
                                if (inputPosVoucher) inputPosVoucher->setText(selCode);
                                posPromoDropdownOpen = false;
                                if (btnPosApplyVoucher) btnPosApplyVoucher->triggerClick();
                                break;
                            }
                        }
                    }
                    break;
                }

                handleBtn(btnPosLock);
                handleBtn(btnPosLogout);
                handleBtn(btnPosRefresh);
                handleBtn(btnPosSeatClear);
                handleBtn(btnPosAddFnb);
                handleBtn(btnPosApplyMember);
                handleBtn(btnPosOpenPointsModal);
                handleBtn(btnPosOpenVoucherPicker);
                handleBtn(btnPosApplyVoucher);
                handleBtn(btnPosCheckout);
                handleBtn(btnPosCancel);

                if (inputPosMemberPhone) {
                    if (event.type == sf::Event::MouseButtonPressed) {
                        inputPosMemberPhone->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (inputPosMemberPhone->getFocused()) {
                            posPromoDropdownOpen = false;
                            posFnbModalOpen = false;
                            posPointsModalOpen = false;
                        }
                    } else if (event.type == sf::Event::TextEntered) {
                        inputPosMemberPhone->handleTextEntered(event.text.unicode);
                    }
                }
                if (inputPosVoucher) {
                    if (event.type == sf::Event::MouseButtonPressed) {
                        // Clicking or typing in voucher field does NOT auto-open picker (use "Chọn mã" button)
                        inputPosVoucher->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::TextEntered) {
                        if (inputPosVoucher->getFocused()) {
                            inputPosVoucher->handleTextEntered(event.text.unicode);
                        }
                    } else if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Enter) {
                        if (inputPosVoucher->getFocused() && btnPosApplyVoucher) {
                            btnPosApplyVoucher->triggerClick();
                        }
                    }
                }
                if (posPaymentMethod == 0 && inputPosCashGiven) {
                    if (event.type == sf::Event::MouseButtonPressed) {
                        inputPosCashGiven->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (inputPosCashGiven->getFocused()) {
                            posPromoDropdownOpen = false;
                            posFnbModalOpen = false;
                            posPointsModalOpen = false;
                        }
                    } else if (event.type == sf::Event::TextEntered) {
                        if (inputPosCashGiven->getFocused()) {
                            if (event.text.unicode == 8 || (event.text.unicode >= '0' && event.text.unicode <= '9')) {
                                inputPosCashGiven->handleTextEntered(event.text.unicode);
                                std::string raw = inputPosCashGiven->getText();
                                std::string digits;
                                for (char c : raw) if (c >= '0' && c <= '9') digits.push_back(c);
                                long long val = 0;
                                if (!digits.empty()) {
                                    try { val = std::stoll(digits); } catch (...) { val = 0; }
                                }
                                inputPosCashGiven->setText(digits.empty() ? "" : formatNumberDots(val));
                                posCustomCashEdited = true;
                                recalculatePosTotals();
                            }
                        }
                    }
                }

                // Mouse wheel scroll over NGÀY, PHIM rows
                if (event.type == sf::Event::MouseWheelScrolled) {
                    float leftColX = sidebarWidth + 14.f;
                    float leftColW = 948.f;

                    if (mousePos.x >= leftColX && mousePos.x <= leftColX + leftColW) {
                        if (mousePos.y >= 80.f && mousePos.y <= 125.f) {
                            int maxDates = std::max(0, static_cast<int>(posAvailableDates.size()) - 5);
                            if (event.mouseWheelScroll.delta < 0 && posDateScrollOffset < maxDates) posDateScrollOffset++;
                            else if (event.mouseWheelScroll.delta > 0 && posDateScrollOffset > 0) posDateScrollOffset--;
                        } else if (mousePos.y >= 126.f && mousePos.y <= 180.f) {
                            int maxMov = std::max(0, static_cast<int>(posAvailableMovieIds.size()) - 4);
                            if (event.mouseWheelScroll.delta < 0 && posMovieScrollOffset < maxMov) posMovieScrollOffset++;
                            else if (event.mouseWheelScroll.delta > 0 && posMovieScrollOffset > 0) posMovieScrollOffset--;
                        }
                    }
                }

                // Keyboard shortcuts (F5 Checkout, ESC Cancel)
                if (event.type == sf::Event::KeyPressed) {
                    if (event.key.code == sf::Keyboard::F5) {
                        if (btnPosCheckout) btnPosCheckout->triggerClick();
                    } else if (event.key.code == sf::Keyboard::Escape) {
                        if (btnPosCancel) btnPosCancel->triggerClick();
                    }
                }

                // Interactive Clicks on Filter Rows, Seat Matrix, Cart Remove Buttons, and Payment Methods
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    float leftColX = sidebarWidth + 14.f;
                    float leftColW = 948.f;
                    float rightStartX = leftColX + leftColW + 14.f;
                    float rightW = 450.f;

                    // 1. Row 1: NGÀY pills & scroll arrows (y = 86.f .. 124.f)
                    float dateRowY = 86.f;
                    int maxVisibleDates = 5;
                    int totalDates = static_cast<int>(posAvailableDates.size());
                    float dateStartX = leftColX + 82.f;
                    float dateBtnW = 144.f;
                    float dateBtnH = 38.f;
                    float dateGap = 10.f;

                    if (mousePos.y >= dateRowY && mousePos.y <= dateRowY + dateBtnH) {
                        if (totalDates > maxVisibleDates) {
                            float arrX = leftColX + leftColW - 70.f;
                            if (mousePos.x >= arrX && mousePos.x <= arrX + 26.f) {
                                if (posDateScrollOffset > 0) posDateScrollOffset--;
                            } else if (mousePos.x >= arrX + 32.f && mousePos.x <= arrX + 58.f) {
                                if (posDateScrollOffset < totalDates - maxVisibleDates) posDateScrollOffset++;
                            }
                        }
                        for (int i = 0; i < maxVisibleDates && (posDateScrollOffset + i) < totalDates; ++i) {
                            float bx = dateStartX + static_cast<float>(i) * (dateBtnW + dateGap);
                            if (mousePos.x >= bx && mousePos.x <= bx + dateBtnW) {
                                posSelectedDateStr = posAvailableDates[posDateScrollOffset + i];
                                bool movieHasStOnDate = false;
                                for (const auto& st : showtimeList) {
                                    if (st.getNgayChieu() == posSelectedDateStr && st.getMaPhim() == posSelectedMovieId) {
                                        movieHasStOnDate = true;
                                        break;
                                    }
                                }
                                if (!movieHasStOnDate) {
                                    for (const auto& st : showtimeList) {
                                        if (st.getNgayChieu() == posSelectedDateStr) {
                                            posSelectedMovieId = st.getMaPhim();
                                            break;
                                        }
                                    }
                                }
                                refreshPosShowtimesDropdown();
                                refreshSeatsForShowtime(currentShowtimeId);
                                break;
                            }
                        }
                    }

                    // 2. Row 2: PHIM cards & scroll arrows (y = 134.f .. 188.f)
                    float movieRowY = 134.f;
                    int maxVisibleMovies = 4;
                    int totalMovies = static_cast<int>(posAvailableMovieIds.size());
                    float movieStartX = leftColX + 82.f;
                    float movieCardW = 196.f;
                    float movieCardH = 54.f;
                    float movieGap = 10.f;

                    if (mousePos.y >= movieRowY && mousePos.y <= movieRowY + movieCardH) {
                        if (totalMovies > maxVisibleMovies) {
                            float arrX = leftColX + leftColW - 64.f;
                            if (mousePos.x >= arrX && mousePos.x <= arrX + 24.f) {
                                if (posMovieScrollOffset > 0) posMovieScrollOffset--;
                            } else if (mousePos.x >= arrX + 28.f && mousePos.x <= arrX + 52.f) {
                                if (posMovieScrollOffset < totalMovies - maxVisibleMovies) posMovieScrollOffset++;
                            }
                        }
                        for (int i = 0; i < maxVisibleMovies && (posMovieScrollOffset + i) < totalMovies; ++i) {
                            float mx = movieStartX + static_cast<float>(i) * (movieCardW + movieGap);
                            if (mousePos.x >= mx && mousePos.x <= mx + movieCardW) {
                                posSelectedMovieId = posAvailableMovieIds[posMovieScrollOffset + i];
                                refreshPosShowtimesDropdown();
                                refreshSeatsForShowtime(currentShowtimeId);
                                break;
                            }
                        }
                    }

                    // 3. Row 3: SUẤT cards (y = 198.f .. 260.f)
                    float stRowY = 198.f;
                    float stStartX = leftColX + 82.f;
                    float stCardW = 200.f;
                    float stCardH = 62.f;
                    float stGap = 10.f;
                    int maxVisibleSt = 4;
                    int totalSt = static_cast<int>(posFilteredShowtimeIds.size());

                    if (mousePos.y >= stRowY && mousePos.y <= stRowY + stCardH) {
                        for (int i = 0; i < maxVisibleSt && i < totalSt; ++i) {
                            float sx = stStartX + static_cast<float>(i) * (stCardW + stGap);
                            if (mousePos.x >= sx && mousePos.x <= sx + stCardW) {
                                if (!posFilteredShowtimeIds[i].empty()) {
                                    currentShowtimeId = posFilteredShowtimeIds[i];
                                    refreshSeatsForShowtime(currentShowtimeId);
                                }
                                break;
                            }
                        }
                    }

                    // 4. Seat Matrix Clicks
                    for (auto& s : currentSeats) {
                        if (s.trangThai != "DaDat") {
                            if (mousePos.x >= s.position.x && mousePos.x <= s.position.x + s.size.x &&
                                mousePos.y >= s.position.y && mousePos.y <= s.position.y + s.size.y) {
                                if (!s.isSelected && currentUserRole == "Staff") {
                                    std::string openCa;
                                    if (!ensureStaffHasOpenShiftForPos(openCa, true)) {
                                        break;
                                    }
                                }
                                s.isSelected = !s.isSelected;
                                if (s.isSelected) {
                                    selectedSeatCodes.push_back(s.maGhe);
                                } else {
                                    for (auto it = selectedSeatCodes.begin(); it != selectedSeatCodes.end(); ++it) {
                                        if (*it == s.maGhe) {
                                            selectedSeatCodes.erase(it);
                                            break;
                                        }
                                    }
                                }
                                recalculatePosTotals();
                                break;
                            }
                        }
                    }

                    // 5. Remove seat ('×') in Card 1 (GHẾ ĐANG CHỌN)
                    float rc1Y = 74.f;
                    float seatClipY = rc1Y + 36.f;
                    float seatClipH = 92.f;
                    float seatRowH = 44.f;
                    float maxSeatScroll = std::max(0.f, static_cast<float>(selectedSeatCodes.size()) * seatRowH - seatClipH);

                    if (mousePos.y >= seatClipY && mousePos.y <= seatClipY + seatClipH) {
                        float itemW = (maxSeatScroll > 0.f) ? (rightW - 36.f) : (rightW - 28.f);
                        float xBtnLeft = rightStartX + 14.f + itemW - 26.f;
                        float xBtnRight = rightStartX + 14.f + itemW;
                        for (size_t i = 0; i < selectedSeatCodes.size(); ++i) {
                            float itemY = rc1Y + 38.f + static_cast<float>(i) * seatRowH - posSeatScrollOffset;
                            if (mousePos.x >= xBtnLeft && mousePos.x <= xBtnRight &&
                                mousePos.y >= itemY && mousePos.y <= itemY + 38.f) {
                                std::string codeToRemove = selectedSeatCodes[i];
                                selectedSeatCodes.erase(selectedSeatCodes.begin() + static_cast<long long>(i));
                                for (auto& s : currentSeats) {
                                    if (s.maGhe == codeToRemove) {
                                        s.isSelected = false;
                                        break;
                                    }
                                }
                                float newMaxSeat = std::max(0.f, static_cast<float>(selectedSeatCodes.size()) * seatRowH - seatClipH);
                                if (posSeatScrollOffset > newMaxSeat) posSeatScrollOffset = newMaxSeat;
                                recalculatePosTotals();
                                break;
                            }
                        }
                    }

                    // 6. Remove F&B item ('×') in Card 2 (F&B ĐÃ CHỌN)
                    float rc2Y = 248.f;
                    std::vector<std::string> uniqueFnbNames;
                    for (const auto& f : posSelectedFnb) {
                        if (std::find(uniqueFnbNames.begin(), uniqueFnbNames.end(), f.first) == uniqueFnbNames.end()) {
                            uniqueFnbNames.push_back(f.first);
                        }
                    }
                    float fnbClipY = rc2Y + 36.f;
                    float fnbClipH = 82.f;
                    float fnbRowH = 42.f;
                    float fnbContentH = (uniqueFnbNames.size() == 1) ? 54.f : static_cast<float>(uniqueFnbNames.size()) * fnbRowH;
                    float maxFnbScroll = std::max(0.f, fnbContentH - fnbClipH);

                    if (mousePos.y >= fnbClipY && mousePos.y <= fnbClipY + fnbClipH) {
                        float fnbItemW = (maxFnbScroll > 0.f) ? (rightW - 36.f) : (rightW - 28.f);
                        float xBtnLeft = rightStartX + 14.f + fnbItemW - 26.f;
                        float xBtnRight = rightStartX + 14.f + fnbItemW;
                        for (size_t i = 0; i < uniqueFnbNames.size(); ++i) {
                            float fy = rc2Y + 38.f + static_cast<float>(i) * fnbRowH - posFnbScrollOffset;
                            float boxH = (uniqueFnbNames.size() == 1) ? 54.f : 38.f;
                            if (mousePos.x >= xBtnLeft && mousePos.x <= xBtnRight &&
                                mousePos.y >= fy && mousePos.y <= fy + boxH) {
                                std::string targetName = uniqueFnbNames[i];
                                for (auto it = posSelectedFnb.begin(); it != posSelectedFnb.end(); ++it) {
                                    if (it->first == targetName) {
                                        posSelectedFnb.erase(it);
                                        break;
                                    }
                                }
                                recalculatePosTotals();
                                break;
                            }
                        }
                    }

                    // 7. Payment Method Cards Click (Tiền mặt, Quét QR, Thẻ POS)
                    float pmY = 582.f + 32.f;
                    float pmW = 134.f;
                    float pmH = 48.f;
                    float pmGap = 10.f;
                    if (mousePos.y >= pmY && mousePos.y <= pmY + pmH) {
                        for (int p = 0; p < 3; ++p) {
                            float px = rightStartX + 14.f + static_cast<float>(p) * (pmW + pmGap);
                            if (mousePos.x >= px && mousePos.x <= px + pmW) {
                                if (posPaymentMethod != p) {
                                    posPaymentMethod = p;
                                    if (posPaymentMethod == 0) {
                                        // Start cash input clean so user enters actual amount received
                                        posCashGivenAmount = 0.0;
                                        posCustomCashEdited = false;
                                        if (inputPosCashGiven) inputPosCashGiven->setText("");
                                    } else {
                                        posCashGivenAmount = 0.0;
                                        posCustomCashEdited = false;
                                        if (inputPosCashGiven) inputPosCashGiven->setText("");
                                    }
                                    recalculatePosTotals();
                                }
                                break;
                            }
                        }
                    }
                }
                break;

            case ActiveTab::CRM: {
                if (crmShowDetailModal) {
                    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
                        crmShowDetailModal = false;
                    } else if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float dmW = 580.f;
                        float dmH = 440.f;
                        float dmX = (1728.f - dmW) * 0.5f;
                        float dmY = (972.f - dmH) * 0.5f;
                        bool outside = (mousePos.x < dmX || mousePos.x > dmX + dmW || mousePos.y < dmY || mousePos.y > dmY + dmH);
                        bool closeX = (mousePos.x >= dmX + dmW - 50.f && mousePos.x <= dmX + dmW - 20.f && mousePos.y >= dmY + 14.f && mousePos.y <= dmY + 44.f);
                        bool closeBtn = (mousePos.x >= dmX + dmW - 124.f && mousePos.x <= dmX + dmW - 24.f && mousePos.y >= dmY + dmH - 52.f && mousePos.y <= dmY + dmH - 16.f);
                        if (outside || closeX || closeBtn) {
                            crmShowDetailModal = false;
                        }
                    }
                    break;
                }
                if (currentUserRole == "Admin" && showCrmAddModal) {
                    if (event.type == sf::Event::MouseButtonPressed) {
                        if (inputCrmName) inputCrmName->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (inputCrmPhone) inputCrmPhone->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (inputCrmEmail) inputCrmEmail->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::TextEntered) {
                        if (inputCrmName) inputCrmName->handleTextEntered(event.text.unicode);
                        if (inputCrmPhone) inputCrmPhone->handleTextEntered(event.text.unicode);
                        if (inputCrmEmail) inputCrmEmail->handleTextEntered(event.text.unicode);
                    }
                    handleBtn(btnCrmSave);
                    handleBtn(btnCrmCancel);
                    break;
                }

                // Calendar date picker popup (Sub-tab 1)
                if (crmSubTab == 1 && crmCalPickerTarget != 0) {
                    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
                        crmCalPickerTarget = 0;
                        break;
                    }
                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        if (handleCrmDatePickerClick(mousePos)) {
                            break;
                        }
                    }
                }

                bool crmDropdownWasOpen = (crmTierDropdown && crmTierDropdown->getExpanded());
                if (crmTierDropdown) {
                    if (event.type == sf::Event::MouseButtonPressed) crmTierDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) crmTierDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseMoved) crmTierDropdown->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseWheelScrolled) crmTierDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                }

                if (crmSearchInput) {
                    std::string beforeQ = crmSearchInput->getText();
                    if (event.type == sf::Event::MouseButtonPressed) crmSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseMoved) crmSearchInput->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) crmSearchInput->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) crmSearchInput->handleTextEntered(event.text.unicode);
                    else if (event.type == sf::Event::KeyPressed) {
                        crmSearchInput->handleKeyPressed(event.key);
                        if (event.key.code == sf::Keyboard::Return) {
                            if (crmSubTab == 0) {
                                crmCustAppliedQuery = crmSearchInput->getText();
                                crmCustSearchPending = false;
                                crmCustSearchDebounceTimer = 0.f;
                                crmCurrentPage = 0;
                            } else {
                                applyCrmHistFilters();
                            }
                        }
                    }
                    if (crmSubTab == 0 && crmSearchInput->getText() != beforeQ) {
                        if (crmSearchInput->getText().empty()) {
                            crmCustAppliedQuery.clear();
                            crmCustSearchPending = false;
                            crmCustSearchDebounceTimer = 0.f;
                            crmCurrentPage = 0;
                        } else {
                            crmCustSearchDebounceTimer = 0.25f;
                            crmCustSearchPending = true;
                        }
                    }
                }

                float crmStartX = sidebarWidth + 24.f;
                bool clickedCalTrigger = false;
                if (crmSubTab == 1) {
                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left && !crmDropdownWasOpen) {
                        float cal1X = crmStartX + 682.f + 176.f - 32.f;
                        float cal2X = crmStartX + 912.f + 176.f - 32.f;
                        if (mousePos.x >= cal1X && mousePos.x <= cal1X + 28.f && mousePos.y >= 306.f && mousePos.y <= 338.f) {
                            openCrmDatePicker(1);
                            clickedCalTrigger = true;
                        } else if (mousePos.x >= cal2X && mousePos.x <= cal2X + 28.f && mousePos.y >= 306.f && mousePos.y <= 338.f) {
                            openCrmDatePicker(2);
                            clickedCalTrigger = true;
                        }
                    }

                    if (!clickedCalTrigger) {
                        auto handleDateInput = [&](std::unique_ptr<UIInputBox>& box) {
                            if (!box) return;
                            std::string beforeTxt = box->getText();
                            if (event.type == sf::Event::MouseButtonPressed) box->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                            else if (event.type == sf::Event::MouseMoved) box->handleMouseMove(mousePos);
                            else if (event.type == sf::Event::MouseButtonReleased) box->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                            else if (event.type == sf::Event::TextEntered) box->handleTextEntered(event.text.unicode);
                            else if (event.type == sf::Event::KeyPressed) {
                                box->handleKeyPressed(event.key);
                                if (event.key.code == sf::Keyboard::Return) applyCrmHistFilters();
                            }
                            if (box->getText() != beforeTxt) {
                                crmHistDraftDatePreset = -1;
                                crmHistDateError.clear();
                            }
                        };
                        handleDateInput(crmFromDateInput);
                        handleDateInput(crmToDateInput);
                    }
                }

                // Handle clicks on Sub-Tab Switcher Bar, Date Presets & History Row Detail Modal
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left && !crmDropdownWasOpen && !clickedCalTrigger) {
                    float startX = crmStartX;
                    float pageRight = 1676.f;
                    float contentW = pageRight - startX;
                    float tabBarY = 136.f;
                    float tab0X = startX + 8.f;
                    float tabW = 212.f;
                    float tab1X = tab0X + tabW + 8.f;

                    // Sub-tab 0: Quản lý Khách hàng
                    if (mousePos.x >= tab0X && mousePos.x <= tab0X + tabW &&
                        mousePos.y >= tabBarY + 6.f && mousePos.y <= tabBarY + 42.f) {
                        if (crmSubTab != 0) switchCrmSubTab(0);
                    }
                    // Sub-tab 1: Lịch sử tích điểm
                    else if (mousePos.x >= tab1X && mousePos.x <= tab1X + tabW &&
                             mousePos.y >= tabBarY + 6.f && mousePos.y <= tabBarY + 42.f) {
                        if (crmSubTab != 1) switchCrmSubTab(1);
                    }
                    // Date Preset pills on Sub-tab 1 (draft only!)
                    else if (crmSubTab == 1 && mousePos.y >= 352.f && mousePos.y <= 384.f) {
                        const float presetWidths[5] = {80.f, 94.f, 80.f, 88.f, 106.f};
                        float px = startX + 150.f;
                        for (int p = 0; p < 5; ++p) {
                            if (mousePos.x >= px && mousePos.x <= px + presetWidths[p]) {
                                applyCrmHistPreset(p);
                                break;
                            }
                            px += presetWidths[p] + 8.f;
                        }
                    }
                    // Clicking a row in Sub-tab 1 opens read-only Member & Invoice Summary Modal
                    else if (crmSubTab == 1 && mousePos.x >= startX + 4.f && mousePos.x <= startX + contentW - 4.f) {
                        float rowStartY = 404.f + 44.f + 42.f;
                        float rowH = 52.f;
                        int rowsPerPage = 7;
                        if (mousePos.y >= rowStartY && mousePos.y < rowStartY + static_cast<float>(rowsPerPage) * rowH) {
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

                            int clickedRow = static_cast<int>((mousePos.y - rowStartY) / rowH);
                            int targetIdx = crmCurrentPage * rowsPerPage + clickedRow;
                            if (clickedRow >= 0 && targetIdx >= 0 && targetIdx < static_cast<int>(filteredHistIndices.size())) {
                                crmSelectedHistIdx = filteredHistIndices[targetIdx];
                                crmShowDetailModal = true;
                            }
                        }
                    }
                }

                if (crmSubTab == 1) handleBtn(btnCrmSearch);
                handleBtn(btnCrmRefresh);
                if (currentUserRole == "Admin" && crmSubTab == 0) handleBtn(btnCrmAddModal);
                handleBtn(btnCrmPrevPage);
                handleBtn(btnCrmNextPage);
                break;
            }

            case ActiveTab::Reports: {
                handleBtn(btnReportFilter);
                handleBtn(btnTxFilterAll);
                handleBtn(btnTxFilterTicket);
                handleBtn(btnTxFilterFnb);
                handleBtn(btnReconcileBalance);
                handleBtn(btnPrintShiftReceipt);
                handleBtn(btnReportPrevPage);
                handleBtn(btnReportNextPage);

                if (reportSearchInput) {
                    if (event.type == sf::Event::MouseButtonPressed) reportSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseMoved) reportSearchInput->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) reportSearchInput->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) {
                        reportSearchInput->handleTextEntered(event.text.unicode);
                        if (reportSearchInput->getText() != reportSearchQuery) {
                            reportSearchQuery = reportSearchInput->getText();
                            applyReportFilters();
                        }
                    } else if (event.type == sf::Event::KeyPressed) {
                        reportSearchInput->handleKeyPressed(event.key);
                        if (reportSearchInput->getText() != reportSearchQuery) {
                            reportSearchQuery = reportSearchInput->getText();
                            applyReportFilters();
                        }
                    }
                }
                if (inputReportStartDate) {
                    std::string beforeTxt = inputReportStartDate->getText();
                    if (event.type == sf::Event::MouseButtonPressed) inputReportStartDate->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseMoved) inputReportStartDate->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) inputReportStartDate->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputReportStartDate->handleTextEntered(event.text.unicode);
                    else if (event.type == sf::Event::KeyPressed) inputReportStartDate->handleKeyPressed(event.key);
                    if (inputReportStartDate->getText() != beforeTxt) {
                        reportHasPendingFilterChanges = true;
                        reportFilterNotice.clear();
                    }
                }
                if (inputReportEndDate) {
                    std::string beforeTxt = inputReportEndDate->getText();
                    if (event.type == sf::Event::MouseButtonPressed) inputReportEndDate->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseMoved) inputReportEndDate->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) inputReportEndDate->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputReportEndDate->handleTextEntered(event.text.unicode);
                    else if (event.type == sf::Event::KeyPressed) inputReportEndDate->handleKeyPressed(event.key);
                    if (inputReportEndDate->getText() != beforeTxt) {
                        reportHasPendingFilterChanges = true;
                        reportFilterNotice.clear();
                    }
                }

                auto handleReportDropEvents = [&](std::unique_ptr<DropdownBox>& drop) {
                    if (!drop) return;
                    if (event.type == sf::Event::MouseMoved) drop->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseWheelScrolled) drop->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    else if (event.type == sf::Event::MouseButtonPressed) {
                        bool wasExp = drop->getExpanded();
                        if (drop->handleMouseButtonPressed(event.mouseButton.button, mousePos) && !wasExp && drop->getExpanded()) {
                            if (reportDateModeDropdown && reportDateModeDropdown.get() != drop.get()) reportDateModeDropdown->setExpanded(false);
                            if (reportShiftDropdown && reportShiftDropdown.get() != drop.get()) reportShiftDropdown->setExpanded(false);
                            if (reportCashierDropdown && reportCashierDropdown.get() != drop.get()) reportCashierDropdown->setExpanded(false);
                            if (reportPaymentDropdown && reportPaymentDropdown.get() != drop.get()) reportPaymentDropdown->setExpanded(false);
                        }
                    } else if (event.type == sf::Event::MouseButtonReleased) drop->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                };

                handleReportDropEvents(reportDateModeDropdown);
                handleReportDropEvents(reportShiftDropdown);
                handleReportDropEvents(reportCashierDropdown);
                handleReportDropEvents(reportPaymentDropdown);

                if (event.type == sf::Event::KeyPressed && event.key.control && event.key.code == sf::Keyboard::K) {
                    if (reportSearchInput) reportSearchInput->setFocused(true);
                }
                break;
            }

            case ActiveTab::Rooms: {
                handleBtn(btnRoomAddNew);
                for (auto& tb : btnRoomTechOptions) handleBtn(tb);
                handleBtn(btnRoomCreate);
                handleBtn(btnRoomUpdate);
                handleBtn(btnRoomDelete);
                handleBtn(btnRoomReset);
                handleBtn(btnRoomPrevPage);
                handleBtn(btnRoomNextPage);

                if (roomFilterDropdown) {
                    if (event.type == sf::Event::MouseMoved) roomFilterDropdown->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseWheelScrolled) roomFilterDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    else if (event.type == sf::Event::MouseButtonPressed) roomFilterDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) roomFilterDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                }

                if (roomStatusDropdown) {
                    if (event.type == sf::Event::MouseMoved) roomStatusDropdown->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseWheelScrolled) roomStatusDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    else if (event.type == sf::Event::MouseButtonPressed) roomStatusDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                }

                if (roomSearchInput) {
                    if (event.type == sf::Event::MouseButtonPressed) roomSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) {
                        roomSearchInput->handleTextEntered(event.text.unicode);
                        roomCurrentPage = 0;
                    }
                }
                if (inputRoomName) {
                    if (event.type == sf::Event::MouseButtonPressed) inputRoomName->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputRoomName->handleTextEntered(event.text.unicode);
                }
                if (inputRoomCapacity) {
                    if (event.type == sf::Event::MouseButtonPressed) inputRoomCapacity->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) {
                        if (event.text.unicode == 8 || (event.text.unicode >= '0' && event.text.unicode <= '9')) {
                            inputRoomCapacity->handleTextEntered(event.text.unicode);
                            int parsed = 0;
                            if (sscanf(inputRoomCapacity->getText().c_str(), "%d", &parsed) == 1 && parsed > 0) {
                                roomFormCapacity = std::clamp(parsed, 1, 500);
                            }
                        }
                    }
                }

                // Table row clicks & pagination page number clicks
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    float leftColX = sidebarWidth + 24.f;
                    float leftColW = 880.f;

                    // Filter rooms
                    std::string q = roomSearchInput ? roomSearchInput->getText() : "";
                    std::transform(q.begin(), q.end(), q.begin(), ::tolower);

                    std::vector<int> filteredIndices;
                    for (size_t i = 0; i < roomList.size(); ++i) {
                        const auto& rm = roomList[i];
                        std::string lp = rm.getLoaiPhong();
                        std::string lpLow = lp;
                        std::transform(lpLow.begin(), lpLow.end(), lpLow.begin(), ::tolower);

                        if (roomFilterType == 1) { // Standard
                            if (lpLow.find("standard") == std::string::npos && lpLow.find("2d") == std::string::npos) continue;
                        } else if (roomFilterType == 2) { // Premium / VIP
                            if (lpLow.find("vip") == std::string::npos && lpLow.find("premium") == std::string::npos) continue;
                        } else if (roomFilterType == 3) { // Đặc biệt
                            if (lpLow.find("imax") == std::string::npos && lpLow.find("4dx") == std::string::npos && lpLow.find("10d") == std::string::npos && lpLow.find("vr") == std::string::npos) continue;
                        }

                        if (!q.empty()) {
                            std::string nameLow = rm.getTenPhong();
                            std::transform(nameLow.begin(), nameLow.end(), nameLow.begin(), ::tolower);
                            std::string idLow = rm.getMaPhong();
                            std::transform(idLow.begin(), idLow.end(), idLow.begin(), ::tolower);
                            if (nameLow.find(q) == std::string::npos && idLow.find(q) == std::string::npos && lpLow.find(q) == std::string::npos) continue;
                        }
                        filteredIndices.push_back(static_cast<int>(i));
                    }

                    int pageSize = 5;
                    int totalPages = std::max(1, (static_cast<int>(filteredIndices.size()) + pageSize - 1) / pageSize);
                    if (roomCurrentPage >= totalPages) roomCurrentPage = totalPages - 1;
                    if (roomCurrentPage < 0) roomCurrentPage = 0;

                    int startIdx = roomCurrentPage * pageSize;
                    float rowStartY = 258.f;
                    float rowH = 88.f;
                    float rowGap = 8.f;

                    for (int row = 0; row < pageSize; ++row) {
                        int itemIdx = startIdx + row;
                        if (itemIdx >= static_cast<int>(filteredIndices.size())) break;

                        float ry = rowStartY + row * (rowH + rowGap);
                        if (mousePos.x >= leftColX + 12.f && mousePos.x <= leftColX + leftColW - 12.f &&
                            mousePos.y >= ry && mousePos.y <= ry + rowH) {
                            int actualIdx = filteredIndices[itemIdx];
                            syncRoomSelectionToForm(actualIdx);
                            break;
                        }
                    }
                }
                break;
            }

            case ActiveTab::Seats: {
                handleBtn(btnSeatSubTabMatrix);
                handleBtn(btnSeatSubTabTypes);

                if (seatSubTab == 0) {
                    handleBtn(btnSeatAddRowQuick);
                    handleBtn(btnSeatListPrev);
                    handleBtn(btnSeatListNext);

                    handleBtn(btnSeatBatchAdd);
                    handleBtn(btnSeatUpdateType);
                    handleBtn(btnSeatDeleteBatch);
                    handleBtn(btnSeatResetForm);

                    // Dropdowns
                    bool dropdownConsumedClick = false;
                    if (seatRoomDropdown) {
                        if (event.type == sf::Event::MouseMoved) seatRoomDropdown->handleMouseMove(mousePos);
                        else if (event.type == sf::Event::MouseWheelScrolled) seatRoomDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                        else if (event.type == sf::Event::MouseButtonPressed) {
                            bool wasExp = seatRoomDropdown->getExpanded();
                            if (seatRoomDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos)) {
                                dropdownConsumedClick = true;
                            }
                            if (!wasExp && seatRoomDropdown->getExpanded() && seatBatchTypeDropdown) {
                                seatBatchTypeDropdown->setExpanded(false);
                            }
                        } else if (event.type == sf::Event::MouseButtonReleased) {
                            seatRoomDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        }
                    }
                    if (seatBatchTypeDropdown && !dropdownConsumedClick) {
                        if (event.type == sf::Event::MouseMoved) seatBatchTypeDropdown->handleMouseMove(mousePos);
                        else if (event.type == sf::Event::MouseWheelScrolled) seatBatchTypeDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                        else if (event.type == sf::Event::MouseButtonPressed) {
                            bool wasExp = seatBatchTypeDropdown->getExpanded();
                            if (seatBatchTypeDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos)) {
                                dropdownConsumedClick = true;
                            }
                            if (!wasExp && seatBatchTypeDropdown->getExpanded() && seatRoomDropdown) {
                                seatRoomDropdown->setExpanded(false);
                            }
                        } else if (event.type == sf::Event::MouseButtonReleased) {
                            seatBatchTypeDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        }
                    }

                    // Inputs
                    if (seatSearchInput && !dropdownConsumedClick) {
                        if (event.type == sf::Event::MouseButtonPressed) seatSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) {
                            seatSearchInput->handleTextEntered(event.text.unicode);
                            seatListPage = 0;
                        }
                    }
                    if (inputSeatBatchRows && !dropdownConsumedClick) {
                        if (event.type == sf::Event::MouseButtonPressed) inputSeatBatchRows->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputSeatBatchRows->handleTextEntered(event.text.unicode);
                    }
                    if (inputSeatBatchCols && !dropdownConsumedClick) {
                        if (event.type == sf::Event::MouseButtonPressed) inputSeatBatchCols->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputSeatBatchCols->handleTextEntered(event.text.unicode);
                    }

                    // Click on Live Interactive Seat Map & Individual Seat Table
                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left && !dropdownConsumedClick) {
                        float leftColX = sidebarWidth + 24.f;
                        float leftColW = 880.f;

                        // 1. Click on Seat Map Boxes
                        std::vector<SeatMapBox> mapBoxes = buildCurrentRoomSeatMapBoxes();
                        for (const auto& box : mapBoxes) {
                            if (box.bounds.contains(mousePos)) {
                                auto it = std::find(seatSelectedCodes.begin(), seatSelectedCodes.end(), box.maGhe);
                                if (it != seatSelectedCodes.end()) {
                                    seatSelectedCodes.erase(it);
                                } else {
                                    seatSelectedCodes.push_back(box.maGhe);
                                }

                                // Sync selected seats to Right Batch Form
                                if (!seatSelectedCodes.empty()) {
                                    std::set<char> selR;
                                    std::set<int> selC;
                                    for (const auto& sc : seatSelectedCodes) {
                                        size_t aLen = 0;
                                        std::string pfx;
                                        while (aLen < sc.size() && std::isalpha(static_cast<unsigned char>(sc[aLen]))) {
                                            pfx.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(sc[aLen]))));
                                            ++aLen;
                                        }
                                        if (aLen > 0 && aLen < sc.size()) {
                                            char rowCh = (pfx == "VIP") ? 'V' : ((pfx == "SW") ? 'S' : pfx[0]);
                                            selR.insert(rowCh);
                                            int c1 = 0, c2 = 0;
                                            std::string rest = sc.substr(aLen);
                                            if (std::sscanf(rest.c_str(), "%d-%d", &c1, &c2) == 2 && c1 > 0 && c2 >= c1) {
                                                for (int k = c1; k <= c2; ++k) selC.insert(k);
                                            } else if (std::sscanf(rest.c_str(), "%d", &c1) == 1 && c1 > 0) {
                                                selC.insert(c1);
                                            }
                                        }
                                    }
                                    std::string rStr = "";
                                    for (char rc : selR) {
                                        if (!rStr.empty()) rStr += ", ";
                                        rStr += rc;
                                    }
                                    std::string cStr = "";
                                    for (int cn : selC) {
                                        if (!cStr.empty()) cStr += ", ";
                                        cStr += std::to_string(cn);
                                    }
                                    if (inputSeatBatchRows) inputSeatBatchRows->setText(rStr);
                                    if (inputSeatBatchCols) inputSeatBatchCols->setText(cStr);

                                    for (size_t ti = 0; ti < seatTypeList.size(); ++ti) {
                                        if (seatTypeList[ti].tenLoai == box.loaiGhe && seatBatchTypeDropdown) {
                                            seatBatchTypeDropdown->setSelectedIndex(static_cast<int>(ti));
                                            break;
                                        }
                                    }
                                }
                                break;
                            }
                        }

                        // 2. Click on Bottom-Left Seat Table ("Danh sách ghế đã cấu hình")
                        std::vector<int> filteredSeatIndices = getFilteredRoomSeatIndices();
                        int pageSize = 5;
                        int totalItems = static_cast<int>(filteredSeatIndices.size());
                        int totalPages = std::max(1, (totalItems + pageSize - 1) / pageSize);
                        if (seatListPage >= totalPages) seatListPage = totalPages - 1;
                        if (seatListPage < 0) seatListPage = 0;

                        float rStartY = 730.f;
                        float rH = 31.f;
                        float colCenter5 = leftColX + 775.f;
                        int startIdx = seatListPage * pageSize;

                        for (int i = 0; i < pageSize && (startIdx + i) < totalItems; ++i) {
                            float ry = rStartY + i * rH;
                            int actualSeatIdx = filteredSeatIndices[startIdx + i];
                            const Seat& targetSeat = allSeats[actualSeatIdx];
                            std::string targetCode = targetSeat.getMaGhe();

                            float btnSize = 26.f;
                            float editBtnX = colCenter5 - 29.f;
                            float delBtnX = colCenter5 + 3.f;
                            float btnY = ry + (rH - btnSize) * 0.5f;

                            bool clickedEditIcon = (mousePos.x >= editBtnX && mousePos.x <= editBtnX + btnSize &&
                                                    mousePos.y >= btnY && mousePos.y <= btnY + btnSize);
                            bool clickedDeleteIcon = (mousePos.x >= delBtnX && mousePos.x <= delBtnX + btnSize &&
                                                      mousePos.y >= btnY && mousePos.y <= btnY + btnSize);

                            // Click Trash icon
                            if (clickedDeleteIcon) {
                                if (isSeatBookedInRoom(seatSelectedRoomId, targetCode)) {
                                    if (confirmPopup) {
                                        confirmPopup->show("CẢNH BÁO NGHIỆP VỤ", "Ghế " + targetCode + " đã có vé bán trong suất chiếu sắp tới. Không thể xóa ghế này!", ButtonStyle::Danger, "Đóng", "");
                                    }
                                    break;
                                }
                                if (confirmPopup) {
                                    std::string selRoom = seatSelectedRoomId;
                                    std::string tCode = targetCode;
                                    confirmPopup->show("XÁC NHẬN XÓA GHẾ", "Bạn có chắc chắn muốn xóa ghế " + tCode + " khỏi phòng " + selRoom + "?", ButtonStyle::Danger, "Xác nhận xóa", "Hủy");
                                    confirmPopup->setOnConfirm([this, selRoom, tCode]() {
                                        allSeats.erase(std::remove_if(allSeats.begin(), allSeats.end(), [&](const Seat& s) {
                                            return s.getMaPhong() == selRoom && s.getMaGhe() == tCode;
                                        }), allSeats.end());
                                        seatSelectedCodes.erase(std::remove(seatSelectedCodes.begin(), seatSelectedCodes.end(), tCode), seatSelectedCodes.end());
                                        db.ghiDanhSachGhe(allSeats);
                                        refreshSeatsRoomDropdown();
                                        refreshShowtimesDropdowns();
                                    });
                                }
                                break;
                            }

                            // Click Pencil icon or Row -> Load into Right Form & Select on Map (or trigger Update if edited)
                            if (mousePos.x >= leftColX + 20.f && mousePos.x <= leftColX + leftColW - 20.f &&
                                mousePos.y >= ry && mousePos.y <= ry + rH) {
                                size_t aLen = 0;
                                std::string pfx;
                                while (aLen < targetCode.size() && std::isalpha(static_cast<unsigned char>(targetCode[aLen]))) {
                                    pfx.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(targetCode[aLen]))));
                                    ++aLen;
                                }
                                if (aLen > 0 && aLen < targetCode.size()) {
                                    char rc = (pfx == "VIP") ? 'V' : ((pfx == "SW") ? 'S' : pfx[0]);
                                    std::string rcStr(1, rc);
                                    std::string colPart = targetCode.substr(aLen);

                                    bool isThisSeatSelected = (seatSelectedCodes.size() == 1 && seatSelectedCodes[0] == targetCode);
                                    bool hasFormChanges = false;
                                    if (isThisSeatSelected) {
                                        if (inputSeatBatchRows && inputSeatBatchRows->getText() != rcStr) hasFormChanges = true;
                                        if (inputSeatBatchCols && inputSeatBatchCols->getText() != colPart) hasFormChanges = true;
                                        if (seatBatchTypeDropdown) {
                                            int selTypeIdx = seatBatchTypeDropdown->getSelectedIndex();
                                            if (selTypeIdx >= 0 && selTypeIdx < static_cast<int>(seatTypeList.size()) &&
                                                seatTypeList[selTypeIdx].tenLoai != targetSeat.getLoaiGhe()) {
                                                hasFormChanges = true;
                                            }
                                        }
                                    }

                                    if (clickedEditIcon && isThisSeatSelected && hasFormChanges && btnSeatUpdateType) {
                                        btnSeatUpdateType->triggerClick();
                                    } else {
                                        if (inputSeatBatchRows) inputSeatBatchRows->setText(rcStr);
                                        if (inputSeatBatchCols) inputSeatBatchCols->setText(colPart);
                                        seatSelectedCodes = {targetCode};

                                        for (size_t ti = 0; ti < seatTypeList.size(); ++ti) {
                                            if (seatTypeList[ti].tenLoai == targetSeat.getLoaiGhe() && seatBatchTypeDropdown) {
                                                seatBatchTypeDropdown->setSelectedIndex(static_cast<int>(ti));
                                                break;
                                            }
                                        }
                                        if (clickedEditIcon && inputSeatBatchRows) {
                                            inputSeatBatchRows->setFocused(true);
                                        }
                                    }
                                }
                                break;
                            }
                        }

                        // 3. Click on Numbered Pagination Buttons (1, 2, 3) at y = 890..916
                        int startPage = std::max(0, std::min(seatListPage - 1, totalPages - 3));
                        int visPages = std::min(3, totalPages);
                        float pBtnSz = 26.f;
                        float pGap = 6.f;
                        float totalPgW = static_cast<float>(visPages + 2) * pBtnSz + static_cast<float>(visPages + 1) * pGap;
                        float pgStartX = leftColX + leftColW - 20.f - totalPgW;
                        for (int p = 0; p < visPages && (startPage + p) < totalPages; ++p) {
                            float px = pgStartX + static_cast<float>(p + 1) * (pBtnSz + pGap);
                            if (mousePos.x >= px && mousePos.x <= px + pBtnSz && mousePos.y >= 890.f && mousePos.y <= 916.f) {
                                seatListPage = startPage + p;
                                break;
                            }
                        }
                    }
                } else if (seatSubTab == 1) {
                    bool filterDrpClicked = false;
                    if (seatTypeFilterDropdown) {
                        if (event.type == sf::Event::MouseMoved) seatTypeFilterDropdown->handleMouseMove(mousePos);
                        else if (event.type == sf::Event::MouseWheelScrolled) seatTypeFilterDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                        else if (event.type == sf::Event::MouseButtonPressed) {
                            if (seatTypeFilterDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos)) {
                                filterDrpClicked = true;
                            }
                        } else if (event.type == sf::Event::MouseButtonReleased) {
                            seatTypeFilterDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        }
                    }
                    if (filterDrpClicked) continue;

                    handleBtn(btnSeatAddNewType);
                    handleBtn(btnSeatPriceHistory);
                    handleBtn(btnSeatTypeFilterAll);
                    handleBtn(btnSeatTypeFilterSingle);
                    handleBtn(btnSeatTypeFilterCouple);
                    handleBtn(btnSeatTypeFilterSpecial);
                    handleBtn(btnSeatPriceMinus);
                    handleBtn(btnSeatPricePlus);
                    handleBtn(btnSeatTypeAdd);
                    handleBtn(btnSeatTypeUpdate);
                    handleBtn(btnSeatTypeDelete);
                    handleBtn(btnSeatTypeReset);

                    if (seatTypeSearchInput) {
                        if (event.type == sf::Event::MouseButtonPressed) seatTypeSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) seatTypeSearchInput->handleTextEntered(event.text.unicode);
                    }
                    if (inputSeatTypeName) {
                        if (event.type == sf::Event::MouseButtonPressed) inputSeatTypeName->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputSeatTypeName->handleTextEntered(event.text.unicode);
                    }
                    if (inputSeatTypePrice) {
                        if (event.type == sf::Event::MouseButtonPressed) inputSeatTypePrice->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) {
                            if (event.text.unicode == 8 || event.text.unicode == '.' || (event.text.unicode >= '0' && event.text.unicode <= '9')) {
                                inputSeatTypePrice->handleTextEntered(event.text.unicode);
                            }
                        }
                    }
                    if (inputSeatTypeDesc) {
                        if (event.type == sf::Event::MouseButtonPressed) inputSeatTypeDesc->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::TextEntered) inputSeatTypeDesc->handleTextEntered(event.text.unicode);
                    }

                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        float leftColX = sidebarWidth + 24.f;
                        float leftColW = 880.f;
                        float rightColX = leftColX + leftColW + 20.f;
                        float rightColW = 500.f;

                        // Build filtered seatType indices (diacritic-insensitive & filtered by seatTypeFilterIdx dropdown)
                        std::string q = seatTypeSearchInput ? UI::removeVietnameseDiacritics(seatTypeSearchInput->getText()) : "";
                        std::vector<int> visTypeIndices;
                        for (size_t i = 0; i < seatTypeList.size(); ++i) {
                            if (seatTypeFilterIdx > 0 && seatTypeFilterIdx <= static_cast<int>(seatTypeList.size())) {
                                if (seatTypeList[i].tenLoai != seatTypeList[seatTypeFilterIdx - 1].tenLoai) continue;
                            }
                            std::string tlLow = UI::removeVietnameseDiacritics(seatTypeList[i].tenLoai);
                            if (!q.empty()) {
                                std::string descLow = UI::removeVietnameseDiacritics(seatTypeList[i].moTa + " " + seatTypeList[i].maLoai);
                                if (tlLow.find(q) == std::string::npos && descLow.find(q) == std::string::npos) continue;
                            }
                            visTypeIndices.push_back(static_cast<int>(i));
                        }

                        float rowStartY = 328.f;
                        float rowH = 64.f;

                        // Click row in Seat Types table
                        for (size_t vi = 0; vi < visTypeIndices.size() && vi < 7; ++vi) {
                            float ry = rowStartY + vi * rowH;
                            if (mousePos.x >= leftColX + 20.f && mousePos.x <= leftColX + leftColW - 20.f && mousePos.y >= ry && mousePos.y <= ry + rowH - 4.f) {
                                int actualIdx = visTypeIndices[vi];
                                if (mousePos.x >= leftColX + 740.f && mousePos.x <= leftColX + 840.f) {
                                    seatTypeList[actualIdx].kichHoatBan = !seatTypeList[actualIdx].kichHoatBan;
                                }
                                syncSeatTypeSelectionToForm(actualIdx);
                                break;
                            }
                        }

                        // Click Circular Color Swatches (Right Form: y = 458.f, diameter = 30.f)
                        float swatchY = 458.f;
                        for (int s = 0; s < 5; ++s) {
                            float sx = rightColX + 28.f + s * 64.f;
                            if (mousePos.x >= sx - 4.f && mousePos.x <= sx + 34.f && mousePos.y >= swatchY - 4.f && mousePos.y <= swatchY + 34.f) {
                                seatTypeColorIdx = s;
                                break;
                            }
                        }

                        // Click Toggle Surcharge / Active Switch (swBoxY = 506.f, h = 46.f)
                        float swBoxY = 506.f;
                        if (mousePos.x >= rightColX + 24.f && mousePos.x <= rightColX + rightColW - 24.f &&
                            mousePos.y >= swBoxY && mousePos.y <= swBoxY + 46.f) {
                            seatTypeSaleActive = !seatTypeSaleActive;
                        }
                    }
                }
                break;
            }

            case ActiveTab::Showtimes: {
                if (showtimeSubTab == 1 && stTimelineCalOpen) {
                    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape) {
                        stTimelineCalOpen = false;
                        break;
                    }
                    if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                        if (handleStTimelineCalendarClick(mousePos)) break;
                    }
                }

                handleBtn(btnStTabList);
                handleBtn(btnStTabTimeline);
                handleBtn(btnStTabByMovie);
                handleBtn(btnStExport);
                handleBtn(btnStNew);

                auto handleStDrop = [&](std::unique_ptr<DropdownBox>& drp) {
                    if (!drp) return;
                    if (event.type == sf::Event::MouseButtonPressed) {
                        bool wasExpanded = drp->getExpanded();
                        drp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        if (!wasExpanded && drp->getExpanded()) {
                            if (stMovieFilterDropdown && stMovieFilterDropdown.get() != drp.get()) stMovieFilterDropdown->setExpanded(false);
                            if (stDateDropdown && stDateDropdown.get() != drp.get()) stDateDropdown->setExpanded(false);
                            if (stRoomDropdown && stRoomDropdown.get() != drp.get()) stRoomDropdown->setExpanded(false);
                            if (stMovieDropdown && stMovieDropdown.get() != drp.get()) stMovieDropdown->setExpanded(false);
                            if (stRoomFormDropdown && stRoomFormDropdown.get() != drp.get()) stRoomFormDropdown->setExpanded(false);
                        }
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        drp->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseMoved) {
                        drp->handleMouseMove(mousePos);
                    } else if (event.type == sf::Event::MouseWheelScrolled) {
                        drp->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    }
                };
                handleStDrop(stMovieFilterDropdown);
                handleStDrop(stDateDropdown);
                handleStDrop(stRoomDropdown);
                handleStDrop(stMovieDropdown);
                handleStDrop(stRoomFormDropdown);

                handleBtn(btnStSave);
                handleBtn(btnStCreate);
                handleBtn(btnStDelete);
                handleBtn(btnStReset);

                if (stSearchInput) {
                    if (event.type == sf::Event::MouseButtonPressed) stSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) stSearchInput->handleTextEntered(event.text.unicode);
                }
                if (inputStDate) {
                    if (event.type == sf::Event::MouseButtonPressed) inputStDate->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) {
                        inputStDate->handleTextEntered(event.text.unicode);
                        refreshFormMovieDropdownForDate();
                    }
                }
                if (inputStTime) {
                    if (event.type == sf::Event::MouseButtonPressed) inputStTime->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputStTime->handleTextEntered(event.text.unicode);
                }

                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    float leftColX = sidebarWidth + 24.f;
                    float leftColW = 880.f;

                    // 4 Footer KPI Cards Click Events
                    float kpiY = ST_KPI_Y;
                    float kpiH = 66.f;
                    float kpiGap = 16.f;
                    float kpiTotalW = 1420.f;
                    float kpiCardW = (kpiTotalW - 3 * kpiGap) / 4.f; // 343.f

                    if (mousePos.y >= kpiY && mousePos.y <= kpiY + kpiH) {
                        // Card 1: Tổng Suất Chiếu -> Bấm vào để TRỞ VỀ QUẢN LÝ NHIỀU SUẤT CHIẾU (Hiển thị đầy đủ tất cả suất chiếu)
                        float c1X = leftColX;
                        if (mousePos.x >= c1X && mousePos.x <= c1X + kpiCardW) {
                            if (stSearchInput) stSearchInput->setText("");
                            if (stMovieFilterDropdown) stMovieFilterDropdown->setSelectedIndex(0);
                            if (stDateDropdown) stDateDropdown->setSelectedIndex(0); // Trở về "Tất cả các ngày"
                            if (stRoomDropdown) stRoomDropdown->setSelectedIndex(0); // Trở về "Tất cả phòng"
                            stMovieFilterVal = "";
                            stDateFilterVal = "";
                            stRoomFilterVal = "";
                            showtimeCurrentPage = 0;
                            selectedShowtimeRowIdx = -1;
                            refreshShowtimesDropdowns();
                        }
                        // Card 2, Card 3, Card 4: Chỉ liên kết với data để hiển thị, khi bấm vào không dịch chuyển qua đâu cả
                    }

                    if (showtimeSubTab == 0) {
                        float tblHeaderY = ST_CARD_Y + 44.f;
                        float rowStartY = tblHeaderY + 34.f;
                        float rowH = 118.f;

                        // Calculate visibleIdx (Case- and diacritic-insensitive!)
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
                                for (const auto& m : movieList) { if (m.getMaPhim() == showtimeList[i].getMaPhim()) { pName = m.getTenPhim(); break; } }
                                std::string pNameClean = removeVietnameseDiacritics(pName);
                                std::string rName = "";
                                for (const auto& r : roomList) { if (r.getMaPhong() == showtimeList[i].getMaPhong()) { rName = r.getTenPhong() + " - " + r.getLoaiPhong(); break; } }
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

                        // Table row clicks
                        for (int r = startIdx; r < endIdx; ++r) {
                            int actualIdx = visibleIdx[r];
                            float ry = rowStartY + (r - startIdx) * rowH;

                            // Sửa Button click (Pencil icon at aColX = leftColX + 780.f, ry + 46.f, 26x26)
                            float aColX = leftColX + 780.f;
                            float icY = ry + 46.f;
                            if (mousePos.x >= aColX && mousePos.x <= aColX + 26.f &&
                                mousePos.y >= icY && mousePos.y <= icY + 26.f) {
                                syncShowtimeSelectionToForm(actualIdx);
                                break;
                            }

                            // Xóa Button click (Trash icon at aColX + 32.f, ry + 46.f, 26x26)
                            if (mousePos.x >= aColX + 32.f && mousePos.x <= aColX + 58.f &&
                                mousePos.y >= icY && mousePos.y <= icY + 26.f) {
                                std::string code = showtimeList[actualIdx].getMaSuatChieu();
                                std::vector<Showtime> backup = showtimeList;
                                showtimeList.erase(showtimeList.begin() + actualIdx);
                                if (!db.ghiDanhSachSuatChieu(showtimeList)) {
                                    showtimeList = backup;
                                    if (confirmPopup) confirmPopup->show("LỖI CƠ SỞ DỮ LIỆU", "Không thể xóa suất chiếu khỏi cơ sở dữ liệu!", ButtonStyle::Danger, "Đóng", "");
                                    break;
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
                                break;
                            }

                            // Row body click selection
                            if (mousePos.x >= leftColX + 8.f && mousePos.x <= leftColX + 770.f &&
                                mousePos.y >= ry && mousePos.y <= ry + rowH - 6.f) {
                                syncShowtimeSelectionToForm(actualIdx);
                                break;
                            }
                        }

                        // Pagination buttons click detection (Exact math alignment!)
                        float footY = ST_CARD_Y + ST_CARD_H - 36.f;
                        float btnSz = 28.f;
                        float btnGap = 6.f;
                        float totalPagingW = (totalPages + 2) * btnSz + (totalPages + 1) * btnGap;
                        float pgX = leftColX + leftColW - 20.f - totalPagingW;

                        // Click Prev '<'
                        if (mousePos.x >= pgX && mousePos.x <= pgX + btnSz && mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                            if (showtimeCurrentPage > 0) showtimeCurrentPage--;
                        }
                        // Click page numbers
                        for (int p = 0; p < totalPages; ++p) {
                            float px = pgX + (p + 1) * (btnSz + btnGap);
                            if (mousePos.x >= px && mousePos.x <= px + btnSz && mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                                showtimeCurrentPage = p;
                            }
                        }
                        // Click Next '>'
                        float nextX = pgX + (totalPages + 1) * (btnSz + btnGap);
                        if (mousePos.x >= nextX && mousePos.x <= nextX + btnSz && mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                            if (showtimeCurrentPage < totalPages - 1) showtimeCurrentPage++;
                        }
                    } else if (showtimeSubTab == 1) {
                        if (showtimeTimelineDate.empty()) showtimeTimelineDate = stTodayStr();
                        if (!stDateFilterVal.empty()) showtimeTimelineDate = stDateFilterVal;

                        // Calendar Date Picker trigger button click
                        float dtBtnX = leftColX + leftColW - 176.f;
                        float dtBtnY = ST_CARD_Y + 10.f;
                        if (mousePos.x >= dtBtnX && mousePos.x <= dtBtnX + 156.f &&
                            mousePos.y >= dtBtnY && mousePos.y <= dtBtnY + 28.f) {
                            openStTimelineCalendar();
                            break;
                        }

                        // Timeline click detection across all 8 rooms
                        float tlStartX = leftColX + 168.f;
                        float tlW = 692.f;
                        float startLaneY = ST_CARD_Y + 76.f;
                        float laneH = 54.f;
                        float laneGap = 6.f;
                        size_t totalLanes = roomList.size();
                        std::string curDateDisplay = showtimeTimelineDate;

                        for (size_t r = 0; r < totalLanes; ++r) {
                            float ly = startLaneY + r * (laneH + laneGap);
                            for (size_t i = 0; i < showtimeList.size(); ++i) {
                                const auto& st = showtimeList[i];
                                if (st.getMaPhong() != roomList[r].getMaPhong()) continue;
                                if (st.getNgayChieu() != curDateDisplay) continue;

                                int sMins = 540;
                                if (!stParseTimeToMinutes(st.getGioBatDau(), sMins)) continue;
                                int dur = 120;
                                for (const auto& m : movieList) { if (m.getMaPhim() == st.getMaPhim()) { dur = m.getThoiLuong(); break; } }

                                float bx = tlStartX + ((sMins - 480) / 960.f) * tlW;
                                float bw = std::max(68.f, (dur / 960.f) * tlW);
                                float by = ly + 4.f;
                                float bh = laneH - 8.f;

                                if (mousePos.x >= bx && mousePos.x <= bx + bw && mousePos.y >= by && mousePos.y <= by + bh) {
                                    syncShowtimeSelectionToForm(static_cast<int>(i));
                                    break;
                                }
                            }
                        }
                    } else if (showtimeSubTab == 2) {
                        // Movie grouped schedule click detection (3 movies per page)
                        int totalMovies = static_cast<int>(movieList.size());
                        int moviesPerPage = 3;
                        int totalPages = std::max(1, (totalMovies + moviesPerPage - 1) / moviesPerPage);
                        if (showtimeCurrentPage >= totalPages) showtimeCurrentPage = totalPages - 1;
                        if (showtimeCurrentPage < 0) showtimeCurrentPage = 0;

                        int startM = showtimeCurrentPage * moviesPerPage;
                        int endM = std::min(startM + moviesPerPage, totalMovies);

                        float startCardY = ST_CARD_Y + 48.f;
                        float cardBlockH = 154.f;
                        float cardGap = 12.f;

                        for (int m = startM; m < endM; ++m) {
                            float cy = startCardY + (m - startM) * (cardBlockH + cardGap);
                            const auto& movie = movieList[m];

                            // Check "+ Thêm suất" button
                            float addBtnX = leftColX + leftColW - 146.f;
                            float addBtnY = cy + 18.f;
                            float addBtnW = 120.f;
                            float addBtnH = 28.f;
                            if (mousePos.x >= addBtnX && mousePos.x <= addBtnX + addBtnW &&
                                mousePos.y >= addBtnY && mousePos.y <= addBtnY + addBtnH) {
                                selectedShowtimeRowIdx = -1;
                                stFormMovieIdx = m;
                                stFormRoomIdx = -1;
                                if (stRoomFormDropdown) stRoomFormDropdown->setSelectedIndex(-1);
                                if (inputStTime) inputStTime->setText("");
                                if (inputStDate) inputStDate->setText("");
                                stLastValidMinutes = -1;
                                refreshFormMovieDropdownForDate();
                                int mappedDropIdx = -1;
                                for (size_t fi = 0; fi < stFilteredMovieIndices.size(); ++fi) {
                                    if (stFilteredMovieIndices[fi] == m) {
                                        mappedDropIdx = static_cast<int>(fi);
                                        break;
                                    }
                                }
                                if (mappedDropIdx < 0 && m >= 0 && m < static_cast<int>(movieList.size())) {
                                    stFilteredMovieIndices.push_back(m);
                                    std::vector<std::string> opts;
                                    for (int idxM : stFilteredMovieIndices) {
                                        const auto& mv = movieList[idxM];
                                        opts.push_back(mv.getTenPhim() + " (" + std::to_string(mv.getThoiLuong()) + " phút)");
                                    }
                                    mappedDropIdx = static_cast<int>(stFilteredMovieIndices.size()) - 1;
                                    if (stMovieDropdown) stMovieDropdown->setOptions(opts, mappedDropIdx);
                                } else if (stMovieDropdown) {
                                    stMovieDropdown->setSelectedIndex(mappedDropIdx);
                                }
                                stFormMovieIdx = m;
                                break;
                            }

                            // Check showtime pills
                            float pillStartX = leftColX + 120.f;
                            float pillY = cy + 86.f;
                            float pillW = 136.f;
                            float pillH = 42.f;
                            float pillGap = 10.f;

                            int pIdx = 0;
                            for (size_t i = 0; i < showtimeList.size(); ++i) {
                                const auto& st = showtimeList[i];
                                if (st.getMaPhim() != movie.getMaPhim()) continue;
                                if (!stDateFilterVal.empty() && st.getNgayChieu() != stDateFilterVal) continue;

                                if (pIdx < 5) {
                                    float px = pillStartX + pIdx * (pillW + pillGap);
                                    if (mousePos.x >= px && mousePos.x <= px + pillW &&
                                        mousePos.y >= pillY && mousePos.y <= pillY + pillH) {
                                        syncShowtimeSelectionToForm(static_cast<int>(i));
                                        break;
                                    }
                                    pIdx++;
                                }
                            }
                        }

                        // SubTab 2 Pagination Clicks
                        float footY = ST_CARD_Y + ST_CARD_H - 36.f;
                        float btnSz = 28.f;
                        float btnGap = 6.f;
                        float totalPagingW = (totalPages + 2) * btnSz + (totalPages + 1) * btnGap;
                        float pgX = leftColX + leftColW - 20.f - totalPagingW;

                        // Click Prev '<'
                        if (mousePos.x >= pgX && mousePos.x <= pgX + btnSz && mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                            if (showtimeCurrentPage > 0) showtimeCurrentPage--;
                        }
                        // Click page numbers
                        for (int p = 0; p < totalPages; ++p) {
                            float px = pgX + (p + 1) * (btnSz + btnGap);
                            if (mousePos.x >= px && mousePos.x <= px + btnSz && mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                                showtimeCurrentPage = p;
                            }
                        }
                        // Click Next '>'
                        float nextX = pgX + (totalPages + 1) * (btnSz + btnGap);
                        if (mousePos.x >= nextX && mousePos.x <= nextX + btnSz && mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                            if (showtimeCurrentPage < totalPages - 1) showtimeCurrentPage++;
                        }
                    }
                }
                break;
            }

            case ActiveTab::Concessions:
                handleBtn(btnFnbTabAll);
                handleBtn(btnFnbTabCombo);
                handleBtn(btnFnbQuickAdd);
                handleBtn(btnFnbCreate);
                handleBtn(btnFnbDelete);
                handleBtn(btnFnbUpdate);
                handleBtn(btnFnbClear);

                if (fnbFormLoai == "Combo") {
                    if (comboItem1Dropdown) {
                        if (event.type == sf::Event::MouseMoved) comboItem1Dropdown->handleMouseMove(mousePos);
                        else if (event.type == sf::Event::MouseButtonPressed) comboItem1Dropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::MouseButtonReleased) comboItem1Dropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::MouseWheelScrolled) comboItem1Dropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    }
                    if (comboItem2Dropdown) {
                        if (event.type == sf::Event::MouseMoved) comboItem2Dropdown->handleMouseMove(mousePos);
                        else if (event.type == sf::Event::MouseButtonPressed) comboItem2Dropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::MouseButtonReleased) comboItem2Dropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                        else if (event.type == sf::Event::MouseWheelScrolled) comboItem2Dropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    }
                }

                if (fnbSearchInput) {
                    if (event.type == sf::Event::MouseButtonPressed) fnbSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) fnbSearchInput->handleTextEntered(event.text.unicode);
                }
                if (inputFnbId && selectedFnbRowIdx < 0) {
                    if (event.type == sf::Event::MouseButtonPressed) inputFnbId->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputFnbId->handleTextEntered(event.text.unicode);
                }
                if (inputFnbName) {
                    if (event.type == sf::Event::MouseButtonPressed) inputFnbName->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputFnbName->handleTextEntered(event.text.unicode);
                }
                if (inputFnbPrice) {
                    if (event.type == sf::Event::MouseButtonPressed) inputFnbPrice->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputFnbPrice->handleTextEntered(event.text.unicode);
                }
                if (inputFnbImage) {
                    if (event.type == sf::Event::MouseButtonPressed) inputFnbImage->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::TextEntered) inputFnbImage->handleTextEntered(event.text.unicode);
                }

                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    float leftColX = sidebarWidth + 24.f;
                    float leftColW = 928.f;
                    float rightColX = sidebarWidth + 968.f;
                    float rightColW = 486.f;
                    float gInputX = rightColX + 24.f;
                    float gInputW = rightColW - 48.f;

                    // 1. Sort toggle button [Mã sản phẩm ↓] on Left Card Header
                    if (mousePos.x >= leftColX + leftColW - 144.f && mousePos.x <= leftColX + leftColW - 22.f &&
                        mousePos.y >= 178.f && mousePos.y <= 208.f) {
                        fnbSortAsc = !fnbSortAsc;
                    }

                    // 2. Service Type Segmented Toggle [Món lẻ | Combo gói] on Right Card
                    if (mousePos.x >= gInputX + 220.f && mousePos.x <= gInputX + 438.f &&
                        mousePos.y >= 400.f && mousePos.y <= 442.f) {
                        float halfSeg = 218.f / 2.f;
                        if (mousePos.x < gInputX + 220.f + halfSeg) {
                            if (fnbFormLoai == "Combo") fnbFormLoai = "Bap";
                        } else {
                            fnbFormLoai = "Combo";
                        }
                    }

                    // 2b. Combo Recipe items interactions (Only active when fnbFormLoai == "Combo")
                    if (fnbFormLoai == "Combo") {
                        auto rIdxs = getRetailFnbIndices();
                        float boxY = 544.f;
                        // Item 1: Stepper [-] & [+] and Name Change
                        if (mousePos.x >= gInputX + gInputW - 76.f && mousePos.x <= gInputX + gInputW - 50.f &&
                            mousePos.y >= boxY + 43.f && mousePos.y <= boxY + 71.f) {
                            if (comboItem1Qty > 1) comboItem1Qty--;
                        }
                        else if (mousePos.x >= gInputX + gInputW - 22.f && mousePos.x <= gInputX + gInputW + 4.f &&
                                 mousePos.y >= boxY + 43.f && mousePos.y <= boxY + 71.f) {
                            comboItem1Qty++;
                        }
                        else if (mousePos.x >= gInputX + 14.f && mousePos.x <= gInputX + gInputW - 140.f &&
                                 mousePos.y >= boxY + 38.f && mousePos.y <= boxY + 76.f) {
                            if (!rIdxs.empty()) comboItem1Idx = (comboItem1Idx + 1) % rIdxs.size();
                        }

                        // Item 2: Stepper [-] & [+] and Name Change
                        if (mousePos.x >= gInputX + gInputW - 76.f && mousePos.x <= gInputX + gInputW - 50.f &&
                            mousePos.y >= boxY + 85.f && mousePos.y <= boxY + 113.f) {
                            if (comboItem2Qty > 1) comboItem2Qty--;
                        }
                        else if (mousePos.x >= gInputX + gInputW - 22.f && mousePos.x <= gInputX + gInputW + 4.f &&
                                 mousePos.y >= boxY + 85.f && mousePos.y <= boxY + 113.f) {
                            comboItem2Qty++;
                        }
                        else if (mousePos.x >= gInputX + 14.f && mousePos.x <= gInputX + gInputW - 140.f &&
                                 mousePos.y >= boxY + 80.f && mousePos.y <= boxY + 118.f) {
                            if (!rIdxs.empty()) comboItem2Idx = (comboItem2Idx + 1) % rIdxs.size();
                        }
                    }

                    // 3. Business Status Toggle Box [Đang bán / Ngừng bán] on Right Card
                    float stY = (fnbFormLoai == "Combo") ? (716.f + 24.f) : (550.f + 24.f);
                    if (mousePos.x >= gInputX + 224.f && mousePos.x <= gInputX + 438.f &&
                        mousePos.y >= stY && mousePos.y <= stY + 42.f) {
                        fnbFormActive = !fnbFormActive;
                    }

                    // 4. Table Row Selection & Direct Status Pill Toggle
                    float rowStartY = 164.f + 54.f + 40.f;
                    float rowH = 78.f;
                    if (mousePos.x >= leftColX && mousePos.x <= leftColX + leftColW &&
                        mousePos.y >= rowStartY && mousePos.y <= rowStartY + 8.f * rowH) {
                        int clickedVisRow = static_cast<int>((mousePos.y - rowStartY) / rowH);
                        std::string q = fnbSearchInput ? fnbSearchInput->getText() : "";
                        std::transform(q.begin(), q.end(), q.begin(), ::tolower);

                        std::vector<int> visibleIdx;
                        for (size_t i = 0; i < fnbList.size(); ++i) {
                            if (fnbSubTab == 1 && fnbList[i].getLoai() != "Combo") continue;
                            if (!q.empty()) {
                                std::string cLow = fnbList[i].getMaMatHang();
                                std::string nLow = fnbList[i].getTenMatHang();
                                std::transform(cLow.begin(), cLow.end(), cLow.begin(), ::tolower);
                                std::transform(nLow.begin(), nLow.end(), nLow.begin(), ::tolower);
                                if (cLow.find(q) == std::string::npos && nLow.find(q) == std::string::npos) continue;
                            }
                            visibleIdx.push_back(static_cast<int>(i));
                        }
                        if (!fnbSortAsc) std::reverse(visibleIdx.begin(), visibleIdx.end());

                        if (clickedVisRow >= 0 && clickedVisRow < static_cast<int>(visibleIdx.size())) {
                            int targetIdx = visibleIdx[clickedVisRow];
                            // If clicked directly on TRẠNG THÁI pill column (leftColX + 775 .. leftColX + 895), toggle status in DB immediately
                            if (mousePos.x >= leftColX + 775.f && mousePos.x <= leftColX + 895.f) {
                                std::string curSt = fnbList[targetIdx].getTrangThaiKinhDoanh();
                                std::string nextSt = (curSt == "DangBan") ? "NgungBan" : "DangBan";
                                fnbList[targetIdx].setTrangThaiKinhDoanh(nextSt);
                                db.ghiDanhSachFAndB(fnbList);
                            }
                            selectedFnbRowIdx = targetIdx;
                            std::string selCode = fnbList[targetIdx].getMaMatHang();
                            inputFnbId->setText(selCode);
                            inputFnbId->setEnabled(false);
                            inputFnbName->setText(fnbList[targetIdx].getTenMatHang());
                            inputFnbPrice->setText(std::to_string(static_cast<long long>(fnbList[targetIdx].getGiaTien())));
                            std::string storedImg = fnbImagePaths.count(selCode) ? fnbImagePaths[selCode] : (selCode + ".jpg");
                            size_t slashPos = storedImg.find_last_of("/\\");
                            std::string dispImg = (slashPos != std::string::npos) ? storedImg.substr(slashPos + 1) : storedImg;
                            if (inputFnbImage) {
                                inputFnbImage->setText(dispImg);
                            }
                            fnbFormLoai = fnbList[targetIdx].getLoai();
                            fnbFormActive = (fnbList[targetIdx].getTrangThaiKinhDoanh() == "DangBan");
                        }
                    }
                }
                break;

            case ActiveTab::ShiftReport:
                if ((currentUserRole == "Admin" || currentUserRole == "Khách") && !adminShowHistorySubView) {
                    if (adminShiftPickerOpen) {
                        handleAdminShiftPickerEvent(event, mousePos);
                        break;
                    }
                    handleBtn(btnAdminShiftRefresh);
                    handleBtn(btnAdminShiftExit);
                    handleBtn(btnAdminShiftHistory);
                    if (adminSelectedShiftId.empty() || adminSelectedShiftIdx < 0) {
                        handleBtn(btnAdminOpenShiftPicker);
                    } else {
                        if (adminNextCashierDropdown) {
                            if (event.type == sf::Event::MouseMoved) adminNextCashierDropdown->handleMouseMove(mousePos);
                            else if (event.type == sf::Event::MouseButtonPressed) adminNextCashierDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                            else if (event.type == sf::Event::MouseButtonReleased) adminNextCashierDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                            else if (event.type == sf::Event::MouseWheelScrolled) adminNextCashierDropdown->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                        }
                        if (inputAdminManagerPin) {
                            if (event.type == sf::Event::MouseButtonPressed) inputAdminManagerPin->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                            else if (event.type == sf::Event::TextEntered) inputAdminManagerPin->handleTextEntered(event.text.unicode);
                            else if (event.type == sf::Event::KeyPressed) inputAdminManagerPin->handleKeyPressed(event.key);
                        }
                        handleBtn(btnAdminCashierHandover);
                        handleBtn(btnAdminManagerApprove);
                        handleBtn(btnAdminManagerReject);
                    }
                } else {
                    if (currentUserRole == "Staff") {
                        if (currentShiftId.empty() || shiftIsClosed) {
                            handleBtn(btnShiftOpenShift);
                        } else {
                            if (inputShiftActualCash) {
                                if (event.type == sf::Event::MouseButtonPressed) inputShiftActualCash->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                                else if (event.type == sf::Event::TextEntered) inputShiftActualCash->handleTextEntered(event.text.unicode);
                                else if (event.type == sf::Event::KeyPressed) inputShiftActualCash->handleKeyPressed(event.key);
                            }
                            handleBtn(btnShiftCalculate);
                            handleBtn(btnShiftCloseShift);
                        }
                    } else {
                        handleBtn(btnShiftExportReport);
                    }
                    if (event.type == sf::Event::MouseWheelScrolled) {
                        sf::Vector2f vSz = window.getView().getSize();
                        float contentW = std::max(800.f, std::max(1100.f, vSz.x) - (sidebarWidth + 20.f) - 20.f);
                        float leftCardW = std::min(436.f, std::round(contentW * 0.31f));
                        float rightPanelX = sidebarWidth + 20.f + leftCardW + 16.f;
                        if (mousePos.x >= rightPanelX && mousePos.y >= 248.f) {
                            shiftHistScrollX -= event.mouseWheelScroll.delta * 42.f;
                            if (shiftHistScrollX < 0.f) shiftHistScrollX = 0.f;
                        }
                    }
                    handleBtn(btnShiftRefresh);
                    handleBtn(btnShiftPrevPage);
                    handleBtn(btnShiftNextPage);
                    if (currentUserRole == "Admin" || currentUserRole == "Khách") {
                        handleBtn(btnAdminShiftHistory);
                    }
                }
                break;

            case ActiveTab::Promotions: {
                handleBtn(btnPromoExport);
                handleBtn(btnPromoNew);
                handleBtn(btnPromoFilterAll);
                handleBtn(btnPromoFilterActive);
                handleBtn(btnPromoFilterUpcoming);
                handleBtn(btnPromoFilterExpired);
                handleBtn(btnPromoCopyCode);
                handleBtn(btnPromoSelectMovie);
                handleBtn(btnPromoCreate);
                handleBtn(btnPromoUpdate);
                handleBtn(btnPromoDelete);
                handleBtn(btnPromoClear);

                if (promoScopeDropdown) {
                    if (event.type == sf::Event::MouseMoved) promoScopeDropdown->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonPressed) promoScopeDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) promoScopeDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                }

                if (event.type == sf::Event::KeyPressed && event.key.control && event.key.code == sf::Keyboard::K) {
                    if (promoSearchInput) promoSearchInput->setFocused(true);
                }

                auto handlePromoInput = [&](std::unique_ptr<UIInputBox>& inp) {
                    if (!inp) return;
                    if (event.type == sf::Event::MouseButtonPressed) {
                        std::string prev = inp->getText();
                        inp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::TextEntered) {
                        std::string prev = inp->getText();
                        inp->handleTextEntered(event.text.unicode);
                        if (inp.get() == promoSearchInput.get() && inp->getText() != prev) {
                            promoCurrentPage = 0;
                        }
                    }
                };

                handlePromoInput(promoSearchInput);
                if (selectedPromoRowIdx < 0) handlePromoInput(inputPromoId);
                handlePromoInput(inputPromoName);
                handlePromoInput(inputPromoCode);
                handlePromoInput(inputPromoPercent);
                handlePromoInput(inputPromoMaxDiscount);
                handlePromoInput(inputPromoStartDate);
                handlePromoInput(inputPromoEndDate);

                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    float leftColX = sidebarWidth + 24.f;
                    float leftColW = 860.f;
                    float rowStartY = 312.f;
                    float rowH = 100.f;

                    std::vector<int> filteredIndices = getFilteredPromoIndices();
                    int totalFiltered = static_cast<int>(filteredIndices.size());
                    int rowsPerPage = 5;
                    int totalPages = std::max(1, (totalFiltered + rowsPerPage - 1) / rowsPerPage);
                    if (promoCurrentPage >= totalPages) promoCurrentPage = totalPages - 1;
                    if (promoCurrentPage < 0) promoCurrentPage = 0;

                    int startIdx = promoCurrentPage * rowsPerPage;
                    int endIdx = std::min(startIdx + rowsPerPage, totalFiltered);
                    int shownCount = std::max(0, endIdx - startIdx);

                    // 1. Table row & code pill clicks
                    for (int r = 0; r < shownCount; ++r) {
                        int actualIdx = filteredIndices[startIdx + r];
                        float ry = rowStartY + r * rowH;

                        // Check click on MÃ CODE pill (x around leftColX + 318..466, y around ry + 32..68)
                        if (mousePos.x >= leftColX + 318.f && mousePos.x <= leftColX + 466.f &&
                            mousePos.y >= ry + 32.f && mousePos.y <= ry + 68.f) {
                            syncPromoSelectionToForm(actualIdx);
                            std::string cStr = promoList[actualIdx].getMaCode();
                            sf::Clipboard::setString(toSfString(cStr));
                            if (confirmPopup) {
                                confirmPopup->show("ĐÃ SAO CHÉP MÃ CODE", "Đã sao chép mã voucher '" + cStr + "' vào bộ nhớ tạm!", ButtonStyle::Primary, "Đóng", "");
                            }
                            break;
                        }

                        // Row body selection click
                        if (mousePos.x >= leftColX + 4.f && mousePos.x <= leftColX + leftColW - 4.f &&
                            mousePos.y >= ry && mousePos.y <= ry + rowH) {
                            syncPromoSelectionToForm(actualIdx);
                            break;
                        }
                    }

                    // 2. Pagination buttons click detection
                    float footY = 824.f;
                    float btnSz = 28.f;
                    float btnGap = 6.f;
                    float totalPagingW = (totalPages + 2) * btnSz + (totalPages + 1) * btnGap;
                    float pgStartX = leftColX + leftColW - 18.f - totalPagingW;

                    // Prev '<'
                    if (mousePos.x >= pgStartX && mousePos.x <= pgStartX + btnSz &&
                        mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                        if (promoCurrentPage > 0) promoCurrentPage--;
                    }
                    // Page numbers 1..N
                    for (int p = 0; p < totalPages; ++p) {
                        float px = pgStartX + (p + 1) * (btnSz + btnGap);
                        if (mousePos.x >= px && mousePos.x <= px + btnSz &&
                            mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                            promoCurrentPage = p;
                        }
                    }
                    // Next '>'
                    float nextX = pgStartX + (totalPages + 1) * (btnSz + btnGap);
                    if (mousePos.x >= nextX && mousePos.x <= nextX + btnSz &&
                        mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                        if (promoCurrentPage < totalPages - 1) promoCurrentPage++;
                    }
                }
                break;
            }

            case ActiveTab::Staff: {
                handleBtn(btnStaffExport);
                handleBtn(btnStaffNew);
                handleBtn(btnStaffFilterAll);
                handleBtn(btnStaffFilterActive);
                handleBtn(btnStaffFilterResigned);
                handleBtn(btnStaffCreate);
                handleBtn(btnStaffUpdate);
                handleBtn(btnStaffDelete);
                handleBtn(btnStaffClear);
                handleBtn(btnStaffPrevPage);
                handleBtn(btnStaffNextPage);

                if (staffGenderDropdown) {
                    if (event.type == sf::Event::MouseMoved) staffGenderDropdown->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonPressed) staffGenderDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) staffGenderDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                }

                if (event.type == sf::Event::KeyPressed && event.key.control && event.key.code == sf::Keyboard::K) {
                    if (staffSearchInput) staffSearchInput->setFocused(true);
                }

                auto handleStaffInput = [&](std::unique_ptr<UIInputBox>& inp) {
                    if (!inp) return;
                    if (event.type == sf::Event::MouseButtonPressed) {
                        inp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::TextEntered) {
                        std::string prev = inp->getText();
                        inp->handleTextEntered(event.text.unicode);
                        if (inp.get() == staffSearchInput.get() && inp->getText() != prev) {
                            staffCurrentPage = 0;
                        }
                    }
                };

                handleStaffInput(staffSearchInput);
                if (selectedStaffRowIdx < 0) handleStaffInput(inputStaffId);
                handleStaffInput(inputStaffName);
                handleStaffInput(inputStaffPhone);
                handleStaffInput(inputStaffBirthDate);
                handleStaffInput(inputStaffCCCD);
                handleStaffInput(inputStaffEmail);

                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    float leftColX = sidebarWidth + 24.f;
                    float leftColW = 910.f;
                    float rowStartY = 338.f;
                    float rowH = 102.f;

                    std::vector<int> filteredIndices = getFilteredStaffIndices();
                    int totalFiltered = static_cast<int>(filteredIndices.size());
                    int rowsPerPage = 5;
                    int totalPages = std::max(1, (totalFiltered + rowsPerPage - 1) / rowsPerPage);
                    if (staffCurrentPage >= totalPages) staffCurrentPage = totalPages - 1;
                    if (staffCurrentPage < 0) staffCurrentPage = 0;

                    int startIdx = staffCurrentPage * rowsPerPage;
                    int endIdx = std::min(startIdx + rowsPerPage, totalFiltered);
                    int shownCount = std::max(0, endIdx - startIdx);

                    // Table rows selection & status pill clicks
                    for (int r = 0; r < shownCount; ++r) {
                        int actualIdx = filteredIndices[startIdx + r];
                        float ry = rowStartY + r * rowH;

                        // Click directly on status pill (leftColX + 780 .. leftColX + 890, ry + 16 .. ry + 56)
                        if (mousePos.x >= leftColX + 780.f && mousePos.x <= leftColX + 890.f &&
                            mousePos.y >= ry + 16.f && mousePos.y <= ry + 56.f) {
                            if (staffUserList[actualIdx].vaiTro == "Admin") {
                                if (confirmPopup) confirmPopup->show("CẢNH BÁO", "Không thể chọn nghỉ làm với Admin để đảm bảo hệ thống luôn có ít nhất một Admin đang hoạt động. Vui lòng quản lý tại mục Quản lý tài khoản!", ButtonStyle::Danger, "Đóng", "");
                                break;
                            }
                            std::string curSt = staffUserList[actualIdx].trangThaiLamViec;
                            staffUserList[actualIdx].trangThaiLamViec = (curSt == "DangLam") ? "DaNghiViec" : "DangLam";
                            saveStaffUsersToDatabase();
                            syncStaffSelectionToForm(actualIdx);
                            break;
                        }

                        // Row click selection
                        if (mousePos.x >= leftColX && mousePos.x <= leftColX + leftColW &&
                            mousePos.y >= ry && mousePos.y <= ry + rowH) {
                            syncStaffSelectionToForm(actualIdx);
                            break;
                        }
                    }

                    // Numbered Pagination clicks at footY = 868.f (synced with renderStaffView)
                    float footY = 868.f;
                    float btnSz = 28.f;
                    float btnGap = 6.f;
                    int visiblePages = std::max(1, std::min(totalPages, 5));
                    int startP = std::max(0, staffCurrentPage - 2);
                    int endP = std::min(totalPages, startP + visiblePages);
                    if (endP - startP < visiblePages) startP = std::max(0, endP - visiblePages);
                    int drawnPages = std::max(1, endP - startP);
                    float totalPagingW = static_cast<float>(drawnPages + 2) * btnSz + static_cast<float>(drawnPages + 1) * btnGap;
                    float pgStartX = leftColX + leftColW - 18.f - totalPagingW;

                    // Page numbers (Prev/Next handled by btnStaffPrevPage/btnStaffNextPage)
                    for (int p = startP; p < endP; ++p) {
                        float px = pgStartX + static_cast<float>(p - startP + 1) * (btnSz + btnGap);
                        if (mousePos.x >= px && mousePos.x <= px + btnSz &&
                            mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                            staffCurrentPage = p;
                        }
                    }

                    // Checkbox "Đã nghỉ làm" in Right Form at rightColX = 1200, y = 664
                    float formRightColX = 1200.f;
                    if (mousePos.x >= formRightColX + 100.f && mousePos.x <= formRightColX + 260.f &&
                        mousePos.y >= 655.f && mousePos.y <= 695.f) {
                        if (selectedStaffRowIdx >= 0 && selectedStaffRowIdx < static_cast<int>(staffUserList.size()) &&
                            staffUserList[selectedStaffRowIdx].vaiTro == "Admin") {
                            if (confirmPopup) confirmPopup->show("CẢNH BÁO", "Không thể chọn nghỉ làm với Admin để đảm bảo hệ thống luôn có ít nhất một Admin đang hoạt động. Vui lòng quản lý tại mục Quản lý tài khoản!", ButtonStyle::Danger, "Đóng", "");
                        } else {
                            staffFormResigned = !staffFormResigned;
                        }
                    }
                }
                break;
            }

            case ActiveTab::Accounts: {
                handleBtn(btnAccountExport);
                handleBtn(btnAccountNew);
                handleBtn(btnAccountFilterAll);
                handleBtn(btnAccountFilterActive);
                handleBtn(btnAccountFilterLocked);
                handleBtn(btnAccountSave);
                handleBtn(btnAccountToggleLock);
                handleBtn(btnAccountRefresh);
                handleBtn(btnAccountClear);
                handleBtn(btnAccountPrevPage);
                handleBtn(btnAccountNextPage);

                if (accountRoleDropdown) {
                    if (event.type == sf::Event::MouseMoved) accountRoleDropdown->handleMouseMove(mousePos);
                    else if (event.type == sf::Event::MouseButtonPressed) accountRoleDropdown->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    else if (event.type == sf::Event::MouseButtonReleased) accountRoleDropdown->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                }

                if (event.type == sf::Event::KeyPressed && event.key.control && event.key.code == sf::Keyboard::K) {
                    if (accountSearchInput) accountSearchInput->setFocused(true);
                }

                auto handleAccountInput = [&](std::unique_ptr<UIInputBox>& inp) {
                    if (!inp) return;
                    if (event.type == sf::Event::MouseButtonPressed) {
                        inp->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::TextEntered) {
                        std::string prev = inp->getText();
                        inp->handleTextEntered(event.text.unicode);
                        if (inp.get() == accountSearchInput.get() && inp->getText() != prev) {
                            accountCurrentPage = 0;
                        }
                    }
                };

                handleAccountInput(accountSearchInput);
                handleAccountInput(inputAccountEmployeeId);
                // inputAccountFullName is read-only
                handleAccountInput(inputAccountUsername);
                handleAccountInput(inputAccountPassword);

                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    float leftColX = sidebarWidth + 24.f;
                    float leftColW = 910.f;
                    float rowStartY = 338.f;
                    float rowH = 102.f;

                    std::vector<int> filteredIndices = getFilteredAccountIndices();
                    int totalFiltered = static_cast<int>(filteredIndices.size());
                    int rowsPerPage = 5;
                    int totalPages = std::max(1, (totalFiltered + rowsPerPage - 1) / rowsPerPage);
                    if (accountCurrentPage >= totalPages) accountCurrentPage = totalPages - 1;
                    if (accountCurrentPage < 0) accountCurrentPage = 0;

                    int startIdx = accountCurrentPage * rowsPerPage;
                    int endIdx = std::min(startIdx + rowsPerPage, totalFiltered);
                    int shownCount = std::max(0, endIdx - startIdx);

                    // Table rows selection & status/action clicks
                    for (int r = 0; r < shownCount; ++r) {
                        int actualIdx = filteredIndices[startIdx + r];
                        float ry = rowStartY + r * rowH;

                        float editBtnX = leftColX + 838.f - 29.f;
                        float delBtnX  = leftColX + 838.f + 3.f;
                        float btnSz    = 26.f;
                        float btnY     = ry + rowH * 0.5f - 13.f;

                        // Click on Edit/Pencil icon (Load to form & focus, or trigger Save if already selected & edited)
                        if (mousePos.x >= editBtnX && mousePos.x <= editBtnX + btnSz &&
                            mousePos.y >= btnY && mousePos.y <= btnY + btnSz) {
                            const auto& st = staffUserList[actualIdx];
                            bool hasFormChanges = false;
                            if (selectedAccountRowIdx == actualIdx) {
                                std::string curPwd = st.matKhau.empty() ? "123456" : st.matKhau;
                                std::string formRole = (accountRoleDropdown && accountRoleDropdown->getSelectedIndex() == 0) ? "Admin" : "Staff";
                                if (inputAccountFullName && inputAccountFullName->getText() != st.hoTen) hasFormChanges = true;
                                if (inputAccountUsername && inputAccountUsername->getText() != st.taiKhoan) hasFormChanges = true;
                                if (inputAccountPassword && inputAccountPassword->getText() != curPwd) hasFormChanges = true;
                                if (accountRoleDropdown && formRole != st.vaiTro) hasFormChanges = true;
                            }
                            if (selectedAccountRowIdx == actualIdx && hasFormChanges && btnAccountSave) {
                                btnAccountSave->triggerClick();
                            } else {
                                syncAccountSelectionToForm(actualIdx);
                                if (inputAccountFullName) inputAccountFullName->setFocused(true);
                            }
                            break;
                        }

                        // Click on Trash/Delete icon (Toggle Lock / Confirm Lock)
                        if (mousePos.x >= delBtnX && mousePos.x <= delBtnX + btnSz &&
                            mousePos.y >= btnY && mousePos.y <= btnY + btnSz) {
                            auto& st = staffUserList[actualIdx];
                            bool isCurrentlyLocked = (st.trangThaiTaiKhoan == "BiKhoa" || st.trangThaiTaiKhoan == "Bị khóa" || st.trangThaiTaiKhoan == "Khoa");
                            if (!isCurrentlyLocked && (st.maNguoiDung == currentUserId || st.taiKhoan == currentUserName)) {
                                if (confirmPopup) confirmPopup->show("KHÔNG THỂ KHÓA", "Không thể khóa tài khoản đang đăng nhập trong phiên làm việc hiện tại!", ButtonStyle::Danger, "Đóng", "");
                            } else if (!isCurrentlyLocked && st.vaiTro == "Admin") {
                                int activeAdminCount = 0;
                                for (const auto& u : staffUserList) {
                                    if (u.vaiTro == "Admin" && u.trangThaiTaiKhoan != "BiKhoa" && u.trangThaiTaiKhoan != "Bị khóa" && u.trangThaiTaiKhoan != "Khoa") activeAdminCount++;
                                }
                                if (activeAdminCount <= 1) {
                                    if (confirmPopup) confirmPopup->show("KHÔNG THỂ KHÓA", "Không thể khóa Admin này vì hệ thống bắt buộc phải có ít nhất một Quản trị viên đang hoạt động!", ButtonStyle::Danger, "Đóng", "");
                                } else {
                                    confirmPopup->show("XÁC NHẬN KHÓA TÀI KHOẢN", "Bạn có chắc chắn muốn khóa tài khoản [" + st.taiKhoan + "] của " + st.hoTen + "?", ButtonStyle::Danger, "Khóa tài khoản", "Hủy");
                                    confirmPopup->setOnConfirm([this, actualIdx]() {
                                        staffUserList[actualIdx].trangThaiTaiKhoan = "BiKhoa";
                                        saveStaffUsersToDatabase();
                                        ActivityLog::ghiNhan(currentUserId, currentUserRole, "KHOA_ACC", "KHÓA tài khoản: " + staffUserList[actualIdx].taiKhoan);
                                        syncAccountSelectionToForm(actualIdx);
                                    });
                                }
                            } else {
                                std::string act = isCurrentlyLocked ? "Mở khóa" : "Khóa";
                                confirmPopup->show("XÁC NHẬN " + act + " TÀI KHOẢN", "Bạn có chắc chắn muốn " + act + " tài khoản [" + st.taiKhoan + "] của " + st.hoTen + "?", ButtonStyle::Danger, act, "Hủy");
                                confirmPopup->setOnConfirm([this, actualIdx, isCurrentlyLocked]() {
                                    staffUserList[actualIdx].trangThaiTaiKhoan = isCurrentlyLocked ? "HoatDong" : "BiKhoa";
                                    saveStaffUsersToDatabase();
                                    ActivityLog::ghiNhan(currentUserId, currentUserRole, isCurrentlyLocked ? "MO_KHOA_ACC" : "KHOA_ACC", (isCurrentlyLocked ? std::string("MỞ KHÓA") : std::string("KHÓA")) + " tài khoản: " + staffUserList[actualIdx].taiKhoan);
                                    syncAccountSelectionToForm(actualIdx);
                                });
                            }
                            break;
                        }

                        // Click on Status Pill -> toggle lock (centered at leftColX + 682, w = 114, h = 30)
                        if (mousePos.x >= leftColX + 625.f && mousePos.x <= leftColX + 739.f &&
                            mousePos.y >= ry + rowH * 0.5f - 15.f && mousePos.y <= ry + rowH * 0.5f + 15.f) {
                            auto& st = staffUserList[actualIdx];
                            bool isCurrentlyLocked = (st.trangThaiTaiKhoan == "BiKhoa" || st.trangThaiTaiKhoan == "Bị khóa" || st.trangThaiTaiKhoan == "Khoa");
                            if (!isCurrentlyLocked && ((!currentUserId.empty() && st.maNguoiDung == currentUserId) || (!currentUserName.empty() && st.taiKhoan == currentUserName))) {
                                if (confirmPopup) confirmPopup->show("KHÔNG THỂ KHÓA", "Không thể khóa tài khoản đang đăng nhập trong phiên làm việc hiện tại!", ButtonStyle::Danger, "Đóng", "");
                                break;
                            }
                            if (!isCurrentlyLocked && st.vaiTro == "Admin") {
                                int activeAdminCount = 0;
                                for (const auto& u : staffUserList) {
                                    if (u.vaiTro == "Admin" && u.trangThaiTaiKhoan != "BiKhoa" && u.trangThaiTaiKhoan != "Bị khóa" && u.trangThaiTaiKhoan != "Khoa") activeAdminCount++;
                                }
                                if (activeAdminCount <= 1) {
                                    if (confirmPopup) confirmPopup->show("KHÔNG THỂ KHÓA", "Không thể khóa Admin này vì hệ thống bắt buộc phải có ít nhất một Quản trị viên đang hoạt động!", ButtonStyle::Danger, "Đóng", "");
                                    break;
                                }
                            }
                            st.trangThaiTaiKhoan = isCurrentlyLocked ? "HoatDong" : "BiKhoa";
                            saveStaffUsersToDatabase();
                            syncAccountSelectionToForm(actualIdx);
                            break;
                        }

                        // Row click selection
                        if (mousePos.x >= leftColX && mousePos.x <= leftColX + leftColW &&
                            mousePos.y >= ry && mousePos.y <= ry + rowH) {
                            syncAccountSelectionToForm(actualIdx);
                            break;
                        }
                    }

                    // Numbered Pagination clicks at footY = 867.f (< and > are handled by btnAccountPrevPage/NextPage)
                    float footY = 867.f;
                    float btnSz = 30.f;
                    float btnGap = 6.f;
                    float totalPagingW = static_cast<float>(totalPages + 2) * btnSz + static_cast<float>(totalPages + 1) * btnGap;
                    float pgStartX = leftColX + leftColW - 18.f - totalPagingW;

                    for (int p = 0; p < totalPages; ++p) {
                        float px = pgStartX + static_cast<float>(p + 1) * (btnSz + btnGap);
                        if (mousePos.x >= px && mousePos.x <= px + btnSz &&
                            mousePos.y >= footY && mousePos.y <= footY + btnSz) {
                            accountCurrentPage = p;
                        }
                    }

                    // Right Form interactions
                    float rightColX = sidebarWidth + 950.f;
                    // Eye icon toggle in Password Box (rightColX + 484 - 52, y = 530..570)
                    if (mousePos.x >= rightColX + 484.f - 52.f && mousePos.x <= rightColX + 484.f - 24.f &&
                        mousePos.y >= 530.f && mousePos.y <= 570.f) {
                        accountShowPassword = !accountShowPassword;
                    }

                    // "Tạo mật khẩu ngẫu nhiên" link (rightColX + 300 .. rightColX + 470, y = 502 .. 526)
                    if (mousePos.x >= rightColX + 300.f && mousePos.x <= rightColX + 470.f &&
                        mousePos.y >= 502.f && mousePos.y <= 526.f) {
                        const char chars[] = "abcdefghjkmnpqrstuvwxyzABCDEFGHJKMNPQRSTUVWXYZ23456789!@#$%";
                        std::string rndPass = "";
                        for (int i = 0; i < 10; ++i) rndPass += chars[rand() % (sizeof(chars) - 1)];
                        if (inputAccountPassword) inputAccountPassword->setText(rndPass);
                    }
                }
                break;
            }

            case ActiveTab::SystemLogs: {
                handleBtn(btnAuditClearFilter);
                handleBtn(btnAuditApplyFilter);

                if (auditSearchInput) {
                    std::string beforeTxt = auditSearchInput->getText();
                    if (event.type == sf::Event::MouseButtonPressed) {
                        auditSearchInput->handleMouseButtonPressed(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::MouseMoved) {
                        auditSearchInput->handleMouseMove(mousePos);
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        auditSearchInput->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    } else if (event.type == sf::Event::TextEntered) {
                        auditSearchInput->handleTextEntered(event.text.unicode);
                    } else if (event.type == sf::Event::KeyPressed) {
                        auditSearchInput->handleKeyPressed(event.key);
                    }
                    if (auditSearchInput->getText() != beforeTxt) {
                        syncAuditPendingFilterFlag();
                    }
                }

                auto handleLogDropdown = [&](std::unique_ptr<DropdownBox>& drp) -> bool {
                    if (!drp) return false;
                    if (event.type == sf::Event::MouseButtonPressed) {
                        bool wasExp = drp->getExpanded();
                        if (drp->handleMouseButtonPressed(event.mouseButton.button, mousePos)) {
                            if (!wasExp && drp->getExpanded()) {
                                if (auditRoleDropdown && auditRoleDropdown.get() != drp.get()) auditRoleDropdown->setExpanded(false);
                                if (auditActionDropdown && auditActionDropdown.get() != drp.get()) auditActionDropdown->setExpanded(false);
                                if (auditUserDropdown && auditUserDropdown.get() != drp.get()) auditUserDropdown->setExpanded(false);
                                if (auditPageSizeDropdown && auditPageSizeDropdown.get() != drp.get()) auditPageSizeDropdown->setExpanded(false);
                            }
                            return true;
                        }
                    } else if (event.type == sf::Event::MouseMoved) {
                        drp->handleMouseMove(mousePos);
                    } else if (event.type == sf::Event::MouseWheelScrolled) {
                        drp->handleMouseWheelScrolled(event.mouseWheelScroll.delta, mousePos);
                    } else if (event.type == sf::Event::MouseButtonReleased) {
                        drp->handleMouseButtonReleased(event.mouseButton.button, mousePos);
                    }
                    return false;
                };

                bool drpConsumed = false;
                if (!drpConsumed) drpConsumed = handleLogDropdown(auditUserDropdown);
                if (!drpConsumed) drpConsumed = handleLogDropdown(auditRoleDropdown);
                if (!drpConsumed) drpConsumed = handleLogDropdown(auditActionDropdown);
                if (!drpConsumed) drpConsumed = handleLogDropdown(auditPageSizeDropdown);

                if (event.type == sf::Event::MouseMoved) {
                    handleLogsMouseMove(mousePos);
                } else if (!drpConsumed && event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    handleLogsClick(mousePos);
                }
                break;
            }

            default:
                break;
        }
    }
}

void CinemaUIApp::update(float dt) {
    if (!isLoggedIn) {
        if (loginInputUser) loginInputUser->update(dt);
        if (loginInputPass) loginInputPass->update(dt);
        return;
    }

    if (searchBar) searchBar->update(dt);
    if (inputCustomerPhone) inputCustomerPhone->update(dt);

    if (currentTab == ActiveTab::SeatBooking) {
        if (inputPosMemberPhone) inputPosMemberPhone->update(dt);
        if (inputPosVoucher) inputPosVoucher->update(dt);
        if (inputPosCashGiven) inputPosCashGiven->update(dt);
        if (posQuickRegModalOpen) {
            if (inputPosQuickRegPhone) inputPosQuickRegPhone->update(dt);
            if (inputPosQuickRegName) inputPosQuickRegName->update(dt);
            if (inputPosQuickRegEmail) inputPosQuickRegEmail->update(dt);
        }
    }
    if (currentTab == ActiveTab::CRM) {
        if (crmSearchInput) crmSearchInput->update(dt);
        if (crmSubTab == 1) {
            if (crmFromDateInput) crmFromDateInput->update(dt);
            if (crmToDateInput) crmToDateInput->update(dt);
        } else if (crmCustSearchPending) {
            crmCustSearchDebounceTimer -= dt;
            if (crmCustSearchDebounceTimer <= 0.f) {
                crmCustSearchPending = false;
                crmCustSearchDebounceTimer = 0.f;
                std::string curQ = crmSearchInput ? crmSearchInput->getText() : "";
                if (curQ != crmCustAppliedQuery) {
                    crmCustAppliedQuery = curQ;
                    crmCurrentPage = 0;
                }
            }
        }
        if (inputCrmName) inputCrmName->update(dt);
        if (inputCrmPhone) inputCrmPhone->update(dt);
        if (inputCrmEmail) inputCrmEmail->update(dt);
    }

    if (currentTab == ActiveTab::Dashboard && dashboardSlider) {
        dashboardSlider->update(dt);
    }

    if (currentTab == ActiveTab::Movies) {
        if (movieSearchInput) movieSearchInput->update(dt);
        if (inputMovieId) inputMovieId->update(dt);
        if (inputMovieTitle) inputMovieTitle->update(dt);
        if (inputMovieDuration) inputMovieDuration->update(dt);
        if (inputMovieReleaseDate) inputMovieReleaseDate->update(dt);
        if (inputMovieEndDate) inputMovieEndDate->update(dt);
        if (inputMovieAgeRating) inputMovieAgeRating->update(dt);
        if (inputMovieGenre) inputMovieGenre->update(dt);
        if (inputMoviePoster) inputMoviePoster->update(dt);
        if (inputMovieDesc) inputMovieDesc->update(dt);
        if (inputGenreId) inputGenreId->update(dt);
        if (inputGenreName) inputGenreName->update(dt);
        if (genreSearchInput) genreSearchInput->update(dt);
        if (inputNewAgeRating) inputNewAgeRating->update(dt);
    }

    if (currentTab == ActiveTab::Concessions) {
        if (fnbSearchInput) fnbSearchInput->update(dt);
        if (inputFnbId) inputFnbId->update(dt);
        if (inputFnbName) inputFnbName->update(dt);
        if (inputFnbPrice) inputFnbPrice->update(dt);
        if (inputFnbNote) inputFnbNote->update(dt);
        if (inputFnbImage) inputFnbImage->update(dt);
    }

    if (currentTab == ActiveTab::Rooms) {
        if (roomSearchInput) roomSearchInput->update(dt);
        if (inputRoomName) inputRoomName->update(dt);
        if (inputRoomCapacity) inputRoomCapacity->update(dt);
    }
    if (currentTab == ActiveTab::Seats) {
        if (seatSearchInput) seatSearchInput->update(dt);
        if (inputSeatBatchRows) inputSeatBatchRows->update(dt);
        if (inputSeatBatchCols) inputSeatBatchCols->update(dt);
        if (seatTypeSearchInput) seatTypeSearchInput->update(dt);
        if (inputSeatTypeName) inputSeatTypeName->update(dt);
        if (inputSeatTypePrice) inputSeatTypePrice->update(dt);
        if (inputSeatTypeDesc) inputSeatTypeDesc->update(dt);
    }
    if (currentTab == ActiveTab::Showtimes) {
        if (stSearchInput) stSearchInput->update(dt);
        if (inputStDate) inputStDate->update(dt);
        if (inputStTime) inputStTime->update(dt);
    }
    if (currentTab == ActiveTab::Concessions && fnbFormLoai == "Combo") {
        if (comboItem1Dropdown) comboItem1Dropdown->drawPopup(window);
        if (comboItem2Dropdown) comboItem2Dropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Promotions) {
        if (promoSearchInput) promoSearchInput->update(dt);
        if (inputPromoId) inputPromoId->update(dt);
        if (inputPromoName) inputPromoName->update(dt);
        if (inputPromoCode) inputPromoCode->update(dt);
        if (inputPromoPercent) inputPromoPercent->update(dt);
        if (inputPromoMaxDiscount) inputPromoMaxDiscount->update(dt);
        if (inputPromoStartDate) inputPromoStartDate->update(dt);
        if (inputPromoEndDate) inputPromoEndDate->update(dt);
    }
    if (currentTab == ActiveTab::Staff) {
        if (staffSearchInput) staffSearchInput->update(dt);
        if (inputStaffId) inputStaffId->update(dt);
        if (inputStaffName) inputStaffName->update(dt);
        if (inputStaffPhone) inputStaffPhone->update(dt);
        if (inputStaffBirthDate) inputStaffBirthDate->update(dt);
        if (inputStaffCCCD) inputStaffCCCD->update(dt);
        if (inputStaffEmail) inputStaffEmail->update(dt);
    }
    if (currentTab == ActiveTab::Accounts) {
        if (accountSearchInput) accountSearchInput->update(dt);
        if (inputAccountEmployeeId) inputAccountEmployeeId->update(dt);
        if (inputAccountFullName) inputAccountFullName->update(dt);
        if (inputAccountUsername) inputAccountUsername->update(dt);
        if (inputAccountPassword) inputAccountPassword->update(dt);
    }
}

void CinemaUIApp::render() {
    window.clear(Theme::BgDark);

    // If not logged in, render the Login Screen
    if (!isLoggedIn) {
        renderLoginView();
        window.display();
        return;
    }

    // Render Active View Content
    switch (currentTab) {
        case ActiveTab::SeatBooking:
            renderSeatBookingView();
            break;
        case ActiveTab::CRM:
            renderCRMView();
            break;
        case ActiveTab::Reports:
            renderReportsView();
            break;
        case ActiveTab::Rooms:
            renderRoomsView();
            break;
        case ActiveTab::Seats:
            renderSeatsView();
            break;
        case ActiveTab::Showtimes:
            renderShowtimesView();
            break;
        case ActiveTab::Movies:
            renderMoviesView();
            break;
        case ActiveTab::Concessions:
            renderConcessionsView();
            break;
        case ActiveTab::ShiftReport:
            renderShiftReportView();
            break;
        case ActiveTab::Promotions:
            renderPromotionsView();
            break;
        case ActiveTab::Staff:
            renderStaffView();
            break;
        case ActiveTab::Accounts:
            renderAccountsView();
            break;
        case ActiveTab::SystemLogs:
            renderLogsView();
            break;
        case ActiveTab::Dashboard:
            renderDashboardView();
            break;
    }

    // Render Fixed Chrome (Top Bar & Sidebar)
    renderSidebar();
    if (currentTab != ActiveTab::SeatBooking && currentTab != ActiveTab::CRM && currentTab != ActiveTab::ShiftReport && currentTab != ActiveTab::Movies && currentTab != ActiveTab::Concessions && currentTab != ActiveTab::Showtimes && currentTab != ActiveTab::Rooms && currentTab != ActiveTab::Seats && currentTab != ActiveTab::Promotions && currentTab != ActiveTab::Staff && currentTab != ActiveTab::Accounts && currentTab != ActiveTab::Reports && currentTab != ActiveTab::SystemLogs) {
        renderTopBar();
    }

    // Render Floating Dropdowns on top
    if (currentTab == ActiveTab::SeatBooking) {
        if (showtimeDropdown) showtimeDropdown->drawPopup(window);
        if (posDateDropdown) posDateDropdown->drawPopup(window);
        if (posMovieDropdown) posMovieDropdown->drawPopup(window);
        if (posShowtimeDropdown) posShowtimeDropdown->drawPopup(window);
        if (posFnbDropdown) posFnbDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::CRM && crmTierDropdown) {
        crmTierDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Movies) {
        if (movieAgeFilterDropdown) movieAgeFilterDropdown->drawPopup(window);
        if (movieFormAgeDropdown) movieFormAgeDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Showtimes) {
        if (stMovieFilterDropdown) stMovieFilterDropdown->drawPopup(window);
        if (stDateDropdown) stDateDropdown->drawPopup(window);
        if (stRoomDropdown) stRoomDropdown->drawPopup(window);
        if (stMovieDropdown) stMovieDropdown->drawPopup(window);
        if (stRoomFormDropdown) stRoomFormDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Concessions && fnbFormLoai == "Combo") {
        if (comboItem1Dropdown) comboItem1Dropdown->drawPopup(window);
        if (comboItem2Dropdown) comboItem2Dropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Promotions) {
        if (promoScopeDropdown) promoScopeDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Staff) {
        if (staffGenderDropdown) staffGenderDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Accounts) {
        if (accountRoleDropdown) accountRoleDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Rooms) {
        if (roomStatusDropdown) roomStatusDropdown->drawPopup(window);
        if (roomFilterDropdown) roomFilterDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Seats) {
        if (seatSubTab == 0) {
            if (seatBatchTypeDropdown) seatBatchTypeDropdown->drawPopup(window);
            if (seatRoomDropdown) seatRoomDropdown->drawPopup(window);
        } else if (seatSubTab == 1) {
            if (seatTypeFilterDropdown) seatTypeFilterDropdown->drawPopup(window);
        }
    }
    if (currentTab == ActiveTab::SystemLogs) {
        if (auditRoleDropdown) auditRoleDropdown->drawPopup(window);
        if (auditActionDropdown) auditActionDropdown->drawPopup(window);
        if (auditUserDropdown) auditUserDropdown->drawPopup(window);
        if (auditPageSizeDropdown) auditPageSizeDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::Reports) {
        if (reportDateModeDropdown) reportDateModeDropdown->drawPopup(window);
        if (reportShiftDropdown) reportShiftDropdown->drawPopup(window);
        if (reportCashierDropdown) reportCashierDropdown->drawPopup(window);
        if (reportPaymentDropdown) reportPaymentDropdown->drawPopup(window);
    }
    if (currentTab == ActiveTab::ShiftReport && (currentUserRole == "Admin" || currentUserRole == "Khách") && !adminShowHistorySubView && !adminShiftPickerOpen && !adminSelectedShiftId.empty()) {
        if (adminNextCashierDropdown) adminNextCashierDropdown->drawPopup(window);
    }

    // Modal dialog for adding custom age limit
    if (showAgeInputDialog) {
        sf::RectangleShape backdrop(sf::Vector2f(1728.f, 972.f));
        backdrop.setFillColor(sf::Color(15, 23, 42, 140));
        window.draw(backdrop);

        float modalW = 440.f;
        float modalH = 220.f;
        float modalX = (1728.f - modalW) / 2.f;
        float modalY = (972.f - modalH) / 2.f;

        RoundedRectRenderer::render(window, sf::Vector2f(modalX, modalY), sf::Vector2f(modalW, modalH), 12.f, sf::Color::White, 1.f, sf::Color(226, 232, 240));

        sf::Text mTitle;
        mTitle.setFont(Theme::FontPrimary);
        mTitle.setCharacterSize(Theme::scaleFont(17));
        mTitle.setStyle(sf::Text::Bold);
        mTitle.setFillColor(sf::Color(15, 23, 42));
        mTitle.setString(toSfString("THÊM GIỚI HẠN ĐỘ TUỔI MỚI"));
        mTitle.setPosition(modalX + 30.f, modalY + 22.f);
        window.draw(mTitle);

        sf::Text mSub;
        mSub.setFont(Theme::FontPrimary);
        mSub.setCharacterSize(Theme::scaleFont(13));
        mSub.setFillColor(sf::Color(100, 116, 139));
        mSub.setString(toSfString("Nhập mã độ tuổi mới để thêm vào danh sách lựa chọn:"));
        mSub.setPosition(modalX + 30.f, modalY + 52.f);
        window.draw(mSub);

        if (inputNewAgeRating) inputNewAgeRating->draw(window);
        if (btnCancelNewAge) btnCancelNewAge->draw(window);
        if (btnSaveNewAge) btnSaveNewAge->draw(window);
    }

    // Modal dialog on topmost layer
    if (confirmPopup) {
        confirmPopup->draw(window);
    }

    window.display();
}


void CinemaUIApp::renderSidebar() {
    // Sidebar background
    sf::RectangleShape sidebar(sf::Vector2f(sidebarWidth, 972.f));
    sidebar.setFillColor(Theme::SidebarBg);
    window.draw(sidebar);

    // Sidebar right border divider
    sf::RectangleShape div(sf::Vector2f(1.5f, 972.f));
    div.setPosition(sidebarWidth, 0.f);
    div.setFillColor(Theme::CardBorder);
    window.draw(div);

    // Logo & Brand Header (Clean enlarged CINESTAR only — removed small descriptions & version badge)
    sf::Text logoText;
    logoText.setFont(Theme::FontCinema);
    logoText.setCharacterSize(Theme::scaleFont(36));
    logoText.setStyle(sf::Text::Bold);
    logoText.setFillColor(sf::Color(6, 182, 212)); // Cyan branding
    logoText.setString(toSfString("CINESTAR"));
    logoText.setPosition(22.f, 16.f);
    window.draw(logoText);

    // Menu Items - Admin excludes SeatBooking (POS) and CRM as requested
    std::vector<std::pair<std::string, ActiveTab>> menuItems;
    bool isStaff = (currentUserRole != "Admin" && currentUserRole != "Khách");
    if (!isStaff) {
        menuItems = {
            {"Quản lý Doanh thu",    ActiveTab::Reports},
            {"Quản lý phòng",        ActiveTab::Rooms},
            {"Quản lý ghế",          ActiveTab::Seats},
            {"Quản lý suất chiếu",   ActiveTab::Showtimes},
            {"Phim & Thể loại",      ActiveTab::Movies},
            {"Quản lý F&B",          ActiveTab::Concessions},
            {"Quản lý Báo cáo ca",   ActiveTab::ShiftReport},
            {"Khuyến mãi SK",        ActiveTab::Promotions},
            {"Quản lý nhân sự",      ActiveTab::Staff},
            {"Quản lý tài khoản",    ActiveTab::Accounts},
            {"Nhật ký hoạt động",    ActiveTab::SystemLogs}
        };
    } else {
        menuItems = {
            {"Bán vé (POS)",         ActiveTab::SeatBooking},
            {"Khách hàng (CRM)",     ActiveTab::CRM},
            {"Chốt ca & Báo cáo",    ActiveTab::ShiftReport}
        };
    }

    float startY = isStaff ? 92.f : 72.f;
    float itemH = 39.f;

    for (size_t i = 0; i < menuItems.size(); ++i) {
        float itemY = startY + static_cast<float>(i) * itemH;
        bool isActive = (currentTab == menuItems[i].second);
        bool isHovered = (i < navButtons.size() && navButtons[i]->getState() == ButtonState::Hovered);

        if (isActive) {
            sf::RectangleShape activeBg(sf::Vector2f(sidebarWidth, itemH));
            activeBg.setPosition(0.f, itemY);
            activeBg.setFillColor(sf::Color(6, 182, 212, 25));
            window.draw(activeBg);

            sf::RectangleShape activeBar(sf::Vector2f(3.5f, itemH));
            activeBar.setPosition(0.f, itemY);
            activeBar.setFillColor(sf::Color(6, 182, 212));
            window.draw(activeBar);
        } else if (isHovered) {
            sf::RectangleShape hoverBg(sf::Vector2f(sidebarWidth, itemH));
            hoverBg.setPosition(0.f, itemY);
            hoverBg.setFillColor(sf::Color(255, 255, 255, 12));
            window.draw(hoverBg);
        }

        sf::Color itemColor = isActive ? sf::Color(6, 182, 212) :
                              (isHovered ? sf::Color(241, 245, 249) : sf::Color(203, 213, 225));

        // Draw Icon according to target tab
        drawSidebarMenuIcon(window, static_cast<int>(menuItems[i].second), sf::Vector2f(20.f, itemY + 11.f), itemColor);

        // Draw Label (+23% font for Staff, original size for Admin)
        sf::Text label;
        label.setFont(Theme::FontPrimary);
        label.setCharacterSize(Theme::scaleFont(isStaff ? 16 : 13));
        if (isActive) label.setStyle(sf::Text::Bold);
        label.setFillColor(itemColor);
        label.setString(toSfString(menuItems[i].first));
        label.setPosition(46.f, isStaff ? (itemY + 8.f) : (itemY + 9.f));
        window.draw(label);
    }

    if (isStaff) {
        float infoY = 796.f;
        sf::Text txtShift;
        txtShift.setFont(Theme::FontPrimary);
        txtShift.setCharacterSize(Theme::scaleFont(14));
        std::string sidebarShiftText = "Ca hiện tại: Chưa mở ca";
        if (!currentShiftId.empty() && !shiftIsClosed) {
            std::string shortStart = currentShiftStartTime.size() >= 5 ? currentShiftStartTime.substr(0, 5) : currentShiftStartTime;
            sidebarShiftText = "Ca hiện tại: " + currentShiftId + (shortStart.empty() ? "" : (" (" + shortStart + ")"));
            txtShift.setFillColor(sf::Color(52, 211, 153));
        } else {
            txtShift.setFillColor(sf::Color(148, 163, 184));
        }
        txtShift.setString(toSfString(sidebarShiftText));
        txtShift.setPosition(18.f, infoY);
        window.draw(txtShift);

        sf::Text txtKiosk;
        txtKiosk.setFont(Theme::FontPrimary);
        txtKiosk.setCharacterSize(Theme::scaleFont(14));
        txtKiosk.setFillColor(sf::Color(148, 163, 184));
        txtKiosk.setString(toSfString(currentPosTerminal.empty() ? "Quầy POS 01" : currentPosTerminal));
        txtKiosk.setPosition(18.f, infoY + 24.f);
        window.draw(txtKiosk);
    }

    // Bottom User Profile Card (STRICTLY ROLE ONLY - NO "Le Tuyet Nhi")
    float profY = 855.f;
    float profH = 96.f;
    RoundedRectRenderer::render(
        window,
        sf::Vector2f(14.f, profY),
        sf::Vector2f(sidebarWidth - 28.f, profH),
        Theme::RadiusMedium,
        Theme::CardBg,
        1.0f,
        Theme::CardBorder
    );

    // Avatar Circle
    sf::CircleShape avatar(17.f);
    avatar.setPosition(26.f, profY + 12.f);
    avatar.setFillColor((currentUserRole == "Admin") ? sf::Color(99, 102, 241) : Theme::Cyan);
    window.draw(avatar);

    sf::Text avText;
    avText.setFont(Theme::FontPrimary);
    avText.setCharacterSize(Theme::scaleFont(12));
    avText.setStyle(sf::Text::Bold);
    avText.setFillColor(Theme::TextPrimary);
    avText.setString((currentUserRole == "Admin") ? "AD" : "ST");
    sf::FloatRect avb = avText.getLocalBounds();
    avText.setPosition(26.f + (34.f - avb.width) / 2.f - avb.left, profY + 12.f + (34.f - avb.height) / 2.f - avb.top);
    window.draw(avText);

    // Role Display - NO PERSONAL NAME "Le Tuyet Nhi" - ONLY ROLE AS REQUESTED
    sf::Text uRole;
    uRole.setFont(Theme::FontPrimary);
    uRole.setCharacterSize(Theme::scaleFont(isStaff ? 17 : 14));
    uRole.setStyle(sf::Text::Bold);
    uRole.setFillColor(sf::Color(248, 250, 252));
    uRole.setString(toSfString(currentUserRole == "Admin" ? "Admin" : "Nhân Viên"));
    uRole.setPosition(68.f, isStaff ? (profY + 8.f) : (profY + 11.f));
    window.draw(uRole);

    sf::Text uSub;
    uSub.setFont(Theme::FontPrimary);
    uSub.setCharacterSize(Theme::scaleFont(isStaff ? 13 : 11));
    uSub.setFillColor(Theme::Success);
    uSub.setString(toSfString(currentUserRole == "Admin" ? "Quản Trị Hệ Thống" : "Nhân Sự Vận Hành"));
    uSub.setPosition(68.f, isStaff ? (profY + 30.f) : (profY + 31.f));
    window.draw(uSub);

    // Logout button
    if (btnLogout) {
        btnLogout->setPosition(sf::Vector2f(26.f, profY + 56.f));
        btnLogout->setSize(sf::Vector2f(sidebarWidth - 52.f, 26.f));
        btnLogout->draw(window);
    }
}

void CinemaUIApp::renderTopBar() {
    float topW = 1728.f - sidebarWidth;
    sf::RectangleShape topBar(sf::Vector2f(topW, topbarHeight));
    topBar.setPosition(sidebarWidth, 0.f);
    topBar.setFillColor(Theme::BgDark);
    window.draw(topBar);

    sf::RectangleShape div(sf::Vector2f(topW, 1.5f));
    div.setPosition(sidebarWidth, topbarHeight);
    div.setFillColor(Theme::CardBorder);
    window.draw(div);

    if (searchBar) {
        searchBar->draw(window);
    }

    // Top Right Info & Live Time
    std::time_t now = std::time(nullptr);
    std::tm* localTime = std::localtime(&now);
    char timeBuf[64];
    std::strftime(timeBuf, sizeof(timeBuf), "%H:%M:%S  |  %d/%m/%Y", localTime);

    sf::Text timeText;
    timeText.setFont(Theme::FontPrimary);
    timeText.setCharacterSize(Theme::SizeBody);
    timeText.setFillColor(Theme::Cyan);
    timeText.setString(timeBuf);
    timeText.setPosition(1728.f - 240.f, (topbarHeight - Theme::SizeBody) / 2.0f);
    window.draw(timeText);
}


} // namespace UI
