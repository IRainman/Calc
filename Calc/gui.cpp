/*
 * Copyright 2009-present Elle Solomina, a.rainman on gmail point com
 */

/**
 * gui.cpp : Defines the user iteraction behaviors for the Calc.
 */

#include "pch.hpp"

#include "formatter.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#ifdef CALC_TESTS_ENABLED
#include "tests.hpp"
#endif

#include "gui.hpp"
//---------------------------------------------------------------------------
/**
 * It's possible to disable this larger code from Calc GUI because Unicode input
 * are really rare and very expensive to parse.
 */
#define CALC_GUI_SUPPORT_UNICODE_INPUT

//---------------------------------------------------------------------------
#ifdef CALC_GUI_SUPPORT_UNICODE_INPUT
#include "gui_unicode_normalizer.hpp"
#ifdef CALC_TESTS_ENABLED
/// TODO: needs separation of GUI tests from HE_GUI_FRAMEWORK tests.
#define CALC_GUI_TESTS_ENABLED
#include "gui_unicode_normalizer_tests.hpp"
#endif
#endif
//---------------------------------------------------------------------------

namespace GUI {

#ifdef _WIN32

#include "resource.h" // GUI symbols

/**
 * @brief Calc GUI window and also it's application itself.
 *
 * @warning [[indeterminate]] is used because before init window isn't usable.
 *          That is the system API requirements.
 */
class CalcApp {
  /**
   * @brief Calc GUI configuration.
   * Matches RC and system internals for correct work.
   */
  struct CalcConfiguration {
    static constexpr const char *reg_key = "Software\\HedgehogInTheCPP\\Calc";

    static constexpr LONG min_width = 354;

    static constexpr LONG min_height = 170;

    static constexpr LONG default_shift = 100;

    static constexpr uint8_t elements = 3;

    /// @see https://learn.microsoft.com/windows/win32/controls/em-limittext
    static constexpr UINT input_max_text_length =
#ifdef HE_GUI_FRAMEWORK_SUPPORT_SET_LIMIT_TEXT
        Calc::maximum_user_input;
#else
        // max is 32k symbols for Edit control and can't be changed:
        32 * 1024;
#endif
    static constexpr UINT input_max_data_size =
        input_max_text_length * sizeof(WCHAR);
  };

  using cfg = CalcConfiguration;

public:
  /*
   * @brief This is the basic initialization of the application.
   *
   * @warning Should be called before WinMain!
   *
   * @see create(), init()
   */
  constexpr explicit inline CalcApp() noexcept {
#ifdef _DEBUG
    _setup_crt_leak_check();
#endif
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DARK_MODE
    init_uxtheme_callers();
#endif
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
    /**
     * Calc is system DPI aware. It for the DPI value once at start. If the DPI
     * changes application will be automatically scaled up or down by the
     * system. Analog to
     * SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
     */
    SetProcessDPIAware();
#endif
#ifdef HE_GUI_FRAMEWORK_SUPPORT_AUTO_RESTART
    /**
     * Calc automatically restarted after a crash, system shutdown or reboot or
     * user session end.
     */
    RegisterApplicationRestart(nullptr, FALSE);
#endif
  }

  CalcApp(CalcApp const &) = delete;
  CalcApp &operator=(CalcApp const &) = delete;
  CalcApp(CalcApp &&) = delete;

  constexpr inline ~CalcApp() noexcept = default;

  /**
   * @brief Perform calculation from the GUI
   *      System UTF-16 input (EditView)
   *              ↓
   *      Unicode normalizer (Normalizer)
   *              ↓
   *       ASCII expression (_equasion)
   *              ↓
   *            Lexer
   *              ↓
   *            Parser
   *              ↓
   *            Token
   *              ↓
   *            Result
   *              ↓
   *    ASCII to system UTF-16 (set_result implicit)
   *              ↓
   *     System UTF-16 result
   */
  [[nodiscard]] constexpr BOOL calc(const WPARAM wP) noexcept {
    if (LOWORD(wP) == IDC_BUTTON_CALC && HIWORD(wP) == BN_CLICKED) {
      const EditView input(_layout.handle(0));

      try {
        Calc::Token token [[indeterminate]];
#ifdef CALC_GUI_SUPPORT_UNICODE_INPUT
        Normalizer to_ascii(input.text(), input.length(), _equasion);
        if (to_ascii.failed()) [[unlikely]] {
          token.position = to_ascii.normalized();
          issue(token, Calc::Issue::unparsable);
#else
        input.read(_equasion);
        if (input.length() != _equasion.length()) [[unlikely]] {
          token.position = _equasion.length();
          issue(token, Calc::Issue::unparsable);
#endif
        } else {
          Calc::Lexer lexer(_equasion);
          Calc::Parser parser(lexer);
          parser.result(token);
        }

        Calc::Result text [[indeterminate]];
        set_result(text.data(), Calc::format(token, text));
      } catch (const std::exception &e) {
        set_exception(e.what());
      }
    }

    return TRUE;
  }

  // clang-format off
  /**
   * @brief Close Calc GUI and save program data.
   */
  [[nodiscard]] constexpr auto close(const HWND window) const noexcept {
    save_program_data(window);
    return EndDialog(window, 0);
  }

  // clang-format on

  /**
   * @brief Create Calc GUI.
   *
   * @warning call init before any usage of any functionality!
   *
   * @see init()
   */
  [[nodiscard]] constexpr static auto create(const HINSTANCE instance,
                                             DlgProc main_proc) noexcept {
    if (SUCCEEDED(DialogBoxParamA(instance, MAKEINTRESOURCEA(IDD_CALC_DIALOG),
                                  nullptr, main_proc,
                                  reinterpret_cast<LPARAM>(instance)))) {
      return EXIT_SUCCESS;
    } else {
      return EXIT_FAILURE;
    }
  }

  /**
   * @brief Initialize Calc GUI and load user data into it.
   *
   * @warning call create first!
   *
   * @see create()
   */
  [[nodiscard]] constexpr BOOL init(const HWND main_window,
                                    const LPARAM lParam) noexcept {
    set_icons(main_window, reinterpret_cast<HINSTANCE>(lParam));

    About::add_to_system_menu(main_window);

    layout_init(main_window);
#ifdef HE_GUI_FRAMEWORK_SUPPORT_EXTENDENT_STYLES
    set_extended_style(_layout.handle(1), ES_EX_ALLOWEOL_ALL);
    set_extended_style(_layout.handle(0), ES_EX_ALLOWEOL_ALL);
#endif
#ifdef HE_GUI_FRAMEWORK_SUPPORT_SET_LIMIT_TEXT
    set_text_limit(_layout.handle(0), cfg::input_max_text_length);
#endif

    try {
      // Allocate user input memory nearby
      _equasion.reserve(cfg::input_max_text_length * 4);
#ifdef CALC_GUI_TESTS_ENABLED
      gui_tests();
      goto_end_of_text(_layout.handle(1));
#endif
      load_program_data(main_window);
    } catch (const std::exception &e) {
      set_exception(e.what());
    }

    goto_end_of_text(_layout.handle(0));

    return TRUE;
  }

  /**
   * @brief Resize Calc window.
   */
  [[nodiscard]] constexpr BOOL resize(const LPARAM lParam) noexcept {
    _layout.resize(LOWORD(lParam), HIWORD(lParam));
    return TRUE;
  }

  /**
   * @brief Set system minimal sizes for Calc window.
   */
  [[nodiscard]] constexpr inline BOOL
  minmaxinfo(const LPARAM lParam) const noexcept {
    const auto lpMMI = reinterpret_cast<LPMINMAXINFO>(lParam);
    lpMMI->ptMinTrackSize.x = _layout.min_x();
    lpMMI->ptMinTrackSize.y = _layout.min_y();
    return TRUE;
  }

  /**
   * @brief Initialize layout helper for resizing.
   */
  constexpr inline void layout_init(const HWND main_window) noexcept {
    // clang-format off
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
    _dpi = dpi(main_window);

    _layout.init_min_sizes(main_window, physical(cfg::min_width, _dpi), physical(cfg::min_height, _dpi));
#else
    _layout.init_min_sizes(main_window, cfg::min_width, cfg::min_height);
#endif
    _layout.init_window(main_window);
    _layout.init_anchor(main_window, 0, IDC_EDIT_INPUT,  Anchor::HorizontalStretch | Anchor::VerticalStretch);
    _layout.init_anchor(main_window, 1, IDC_EDIT_RESULT, Anchor::Right | Anchor::Bottom);
    _layout.init_anchor(main_window, 2, IDC_BUTTON_CALC, Anchor::Right | Anchor::Bottom);
                       static_assert(3 == cfg::elements);
    // clang-format on
  }
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DARK_MODE
  [[nodiscard]] constexpr inline auto &theme() noexcept { return _theme; }
#endif
  [[nodiscard]] constexpr inline auto &about() noexcept { return _about; }

private:
#ifdef CALC_GUI_TESTS_ENABLED
  /**
   * @brief Run tests for Unicode Normalizer and HE_GUI_FRAMEWORK
   *
   * @return Tests result to the result Edit
   *
   * @see normalizer_tests, Normalizer, Edit, EditView
   */
  constexpr inline void gui_tests() {
    std::string output [[indeterminate]];
    output.resize(cfg::input_max_text_length);
    auto output_end = output.data();

    const auto start = std::chrono::steady_clock::now();
#ifdef CALC_TESTS_DEV_ENABLED // Development
    unsigned int failed = 0;
#else // Performance
    std::wstring wide_string [[indeterminate]];
    wide_string.resize(cfg::input_max_text_length);
    constexpr unsigned int count = 1'000'000;
    for (unsigned int i = count + 1; --i != 0;)
#endif
    for (const auto &test : normalizer_tests) {
#ifdef CALC_TESTS_DEV_ENABLED // Development
      // Write UTF-8 text to the input Edit
      {
        Edit input(_layout.handle(0), cfg::input_max_text_length);
        input.write(test.input);
      }
      // Read UTF-16 text from the input EditView
      {
        const EditView input(_layout.handle(0));

        // Convert UTF-16 text to ASCII representation
        Normalizer normalizer(input.text(), input.length(), _equasion);

        // If result unexpected:
        if (test.failed != normalizer.failed() || test.output != _equasion) {
          ++failed;
          output_end =
              fmt::format_to(output_end,
                             FMT_COMPILE("Test: \"{}\"\n"
                                         "should fail = {}\n"
                                         "is failed   = {}\n"
                                         "output = \"{}\"\n"
                                         "expect = \"{}\"\n\n"),
                             test.input, test.failed, normalizer.failed(),
                             _equasion, test.output);
        }
      }
#else
        // Convert UTF-8 text to the UTF-16 text for the test
        const UINT length = static_cast<UINT>(MultiByteToWideChar(
            CP_UTF8, 0, test.input.data(), test.input.length(),
            wide_string.data(), cfg::input_max_text_length));

        // Convert UTF-16 text to ASCII representation with normalization
        [[maybe_unused]] Normalizer normalizer(wide_string.data(), length,
                                               _equasion);
#endif
    }

    const auto end = std::chrono::steady_clock::now();
#ifdef CALC_TESTS_DEV_ENABLED // Development
    output_end = fmt::format_to(
        output_end, FMT_COMPILE("GUI {}|{}, {}us/case"),
        normalizer_tests.size() - static_cast<size_t>(failed), failed,
        std::chrono::duration_cast<std::chrono::microseconds>(
            (end - start) / normalizer_tests.size())
            .count());
#else // Performance
    output_end =
        fmt::format_to(output_end, FMT_COMPILE("Normalizer {}ns/case."),
                       std::chrono::duration_cast<std::chrono::nanoseconds>(
                           (end - start) / (normalizer_tests.size() * count))
                           .count());
#endif
    Edit input(_layout.handle(1), cfg::input_max_text_length);
    input.write(output.data(), output_end);
  }
#endif
  /**
   * @brief Set exception text to the result Edit
   */
  constexpr inline void set_exception(const char *text) const noexcept {
    set_text(_layout.handle(1), text);
  }

  /**
   * @brief Set result text to the result Edit
   */
  constexpr inline void set_result(const char *text,
                                   const char *text_end) const noexcept {
    set_text(_layout.handle(1), text, text_end);
  }

  /**
   * @brief Set result text to the result Edit
   */
  constexpr inline void set_result(const char *text,
                                   const UINT size) const noexcept {
    set_text(_layout.handle(1), text, size);
  }

  /**
   * @brief Load Calc data from the system database
   */
  constexpr inline void load_program_data(const HWND main_window) {
    Edit input(_layout.handle(0), cfg::input_max_text_length);
    const RegRead reg(HKEY_CURRENT_USER, cfg::reg_key);
#ifdef CALC_TESTS_ENABLED
    const auto tests = Calc::tests();
    input.write(tests.data(), static_cast<UINT>(tests.size()));
#else
    input.set_size(reg.read("input", input.data(), input.size()));
#endif
    const auto flags = reg.read("flags");
    const auto show = reg.read("showCmd");

    const auto left = reg.read("left");
    const auto top = reg.read("top");
    const auto right = reg.read("right");
    const auto bottom = reg.read("bottom");
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
    const auto saved_dpi = reg.read("savedDpi");
#endif
    WINDOWPLACEMENT wp [[indeterminate]];
    wp.length = sizeof(wp);
    wp.flags = static_cast<UINT>(flags ? *flags : 0);
    wp.showCmd = static_cast<UINT>(show ? *show : SW_SHOWNORMAL);

    if (left && top && right && bottom) {
      // -> use saved position
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
      if (saved_dpi) {
        // -> use with saved dpi
        const auto dpi = *saved_dpi;
        wp.rcNormalPosition.left = physical(*left, dpi);
        wp.rcNormalPosition.top = physical(*top, dpi);
        wp.rcNormalPosition.right = physical(*right, dpi);
        wp.rcNormalPosition.bottom = physical(*bottom, dpi);
      } else {
#endif
        // -> use as is
        wp.rcNormalPosition.left = *left;
        wp.rcNormalPosition.top = *top;
        wp.rcNormalPosition.right = *right;
        wp.rcNormalPosition.bottom = *bottom;
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
      }
#endif
    } else {
      // -> use default position
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
      const auto shift = physical(cfg::default_shift, _dpi);
#else
      const auto &shift = cfg::default_shift;
#endif
      wp.rcNormalPosition.left = shift;
      wp.rcNormalPosition.top = shift;
      wp.rcNormalPosition.right = _layout.min_width() + shift;
      wp.rcNormalPosition.bottom = _layout.min_height() + shift;
    }
    SetWindowPlacement(main_window, &wp);
  }

  /**
   * @brief Save Calc data to the system database
   */
  constexpr inline void
  save_program_data(const HWND main_window) const noexcept {
    const RegWrite reg(HKEY_CURRENT_USER, cfg::reg_key);
#ifndef CALC_TESTS_ENABLED
    const EditView input(_layout.handle(0));
    reg.write("input", input.data(), input.size());
#endif
    WINDOWPLACEMENT wp [[indeterminate]];
    wp.length = sizeof(wp);
    GetWindowPlacement(main_window, &wp);
    reg.write("flags", wp.flags);
    reg.write("showCmd", wp.showCmd);
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
    reg.write("left", logical(wp.rcNormalPosition.left, _dpi));
    reg.write("top", logical(wp.rcNormalPosition.top, _dpi));
    reg.write("right", logical(wp.rcNormalPosition.right, _dpi));
    reg.write("bottom", logical(wp.rcNormalPosition.bottom, _dpi));
    reg.write("savedDpi", _dpi);
#else
    reg.write("left", wp.rcNormalPosition.left);
    reg.write("top", wp.rcNormalPosition.top);
    reg.write("right", wp.rcNormalPosition.right);
    reg.write("bottom", wp.rcNormalPosition.bottom);
#endif
  }

  /**
   * @brief About window helpers
   */
  struct About {
    /// @brief Add "About..." menu item to system menu for main window.
    static constexpr inline void
    add_to_system_menu(const HWND main_window) noexcept {
      const auto system_menu = GetSystemMenu(main_window, FALSE);
      AppendMenuA(system_menu, MF_SEPARATOR, FALSE, nullptr);
      AppendMenuA(system_menu, MF_STRING, IDM_ABOUTBOX, "&About...");
    }

    /// @brief Create about window
    [[nodiscard]] static constexpr BOOL
    create(const HWND main_window, WPARAM wParam, DlgProc about_proc) noexcept {
      // IDM_ABOUTBOX must be in the system command range.
      static_assert(IDM_ABOUTBOX < 0xF000);
      static_assert((IDM_ABOUTBOX & 0xFFF0) == IDM_ABOUTBOX);
      if ((wParam & 0xFFF0) == IDM_ABOUTBOX &&
          SUCCEEDED(DialogBoxParamA(GetModuleHandleA(nullptr),
                                    MAKEINTRESOURCEA(IDD_ABOUTBOX), main_window,
                                    about_proc, FALSE))) {
        return TRUE;
      } else {
        return FALSE;
      }
    }
#ifdef HE_GUI_FRAMEWORK_SUPPORT_LINK_WINDOW
    /// @brief Open homepage of the Calc
    [[nodiscard]] static constexpr BOOL
    open_homepage(const HWND about_window, const LPARAM lParam) noexcept {
      return open_link(about_window, lParam, IDC_LINK_HOMEPAGE);
    }
#endif
    /// @brief Close about window
    [[nodiscard]] static constexpr BOOL close(const HWND about_window,
                                              const WPARAM wParam) noexcept {
      if (LOWORD(wParam) == IDCANCEL) {
        return EndDialog(about_window, FALSE);
      } else {
        return FALSE;
      }
    }
  };

  static constexpr About _about [[indeterminate]];

  /**
   * @brief Set Calc icons (small and big)
   *
   * @param main_window Handle to the application window.
   *
   * @param instance Handle to the application instance.
   */
  static constexpr inline void set_icons(const HWND main_window,
                                         const HINSTANCE instance) noexcept {
    // clang-format off
    set_application_icons(main_window, instance,
        MAKEINTRESOURCEA(IDR_MAINFRAME_SMALL),
        MAKEINTRESOURCEA(IDR_MAINFRAME_BIG));
    // clang-format on
  }

  [[no_unique_address]] std::string _equasion [[indeterminate]];

  [[no_unique_address]] Layout<cfg::elements> _layout [[indeterminate]];
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DARK_MODE
  [[no_unique_address]] Theme _theme [[indeterminate]];
#endif
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DPI_CHANGES
  [[no_unique_address]] UINT _dpi [[indeterminate]];
#endif
};

static CalcApp gui;

/// @brief About dialog callback processing (resource-based).
constexpr static INT_PTR CALLBACK about_proc(const HWND about_window,
                                             const UINT message,
                                             const WPARAM wParam,
                                             const LPARAM lParam) noexcept {
  switch (message) {
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DARK_MODE
  case WM_INITDIALOG:
    gui.theme().apply(about_window);
    return TRUE;
  case WM_CTLCOLORDLG:
    return gui.theme().dialog_background();
  case WM_CTLCOLORSTATIC:
    return gui.theme().static_control(wParam);
  case WM_SYSCOLORCHANGE:
    gui.theme().apply(about_window, true);
    return TRUE;
#endif
#ifdef HE_GUI_FRAMEWORK_SUPPORT_LINK_WINDOW
  case WM_NOTIFY:
    return gui.about().open_homepage(about_window, lParam);
#endif
  case WM_COMMAND:
    return gui.about().close(about_window, wParam);
  default:
    return FALSE;
  }
}

/// @brief dialog callback processing (resource-based).
constexpr static INT_PTR CALLBACK main_proc(const HWND main_window,
                                            const UINT message,
                                            const WPARAM wParam,
                                            const LPARAM lParam) noexcept {
  switch (message) {
  case WM_GETMINMAXINFO:
    return gui.minmaxinfo(lParam);
  case WM_SIZE:
    return gui.resize(lParam);
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DARK_MODE
  case WM_CTLCOLORDLG:
    return gui.theme().dialog_background();
  case WM_CTLCOLOREDIT:
    return gui.theme().edit(wParam);
  case WM_CTLCOLORSTATIC:
    return gui.theme().static_control(wParam);
  case WM_SYSCOLORCHANGE:
    gui.theme().apply(main_window, true, true);
    return TRUE;
#endif
  case WM_COMMAND:
    return gui.calc(wParam);
  case WM_SYSCOMMAND:
    return gui.about().create(main_window, wParam, about_proc);
  case WM_INITDIALOG:
#ifdef HE_GUI_FRAMEWORK_SUPPORT_DARK_MODE
    gui.theme().init(main_window);
#endif
    return gui.init(main_window, lParam);
#ifdef HE_GUI_FRAMEWORK_SUPPORT_AUTO_RESTART
  case WM_ENDSESSION:
    return TRUE;
#endif
  case WM_CLOSE:
    return gui.close(main_window);
  default:
    return FALSE;
  }
}

} // namespace GUI

/// @brief Calc entrypoint in Win32 GUI
int WINAPI WinMain(const GUI::HINSTANCE instance,
                   const GUI::HINSTANCE /*prev_instance*/,
                   const GUI::LPSTR /*cmd_line*/, const int /*cmd_show*/) {
  return GUI::gui.create(instance, GUI::main_proc);
}

#else

} // namespace GUI

// TODO Qt

/// @brief Calc entrypoint in Qt mode
[[noreturn]] int main(int /*argc*/, char ** /*argv[]*/) {
  fmt::print(FMT_COMPILE("Calc doesn't support your platform yet.\n"));
}

#endif
