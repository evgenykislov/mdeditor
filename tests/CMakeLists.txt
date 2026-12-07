find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)

# Собирает тестовую программу и регистрирует её в CTest.
function(mdeditor_add_test name library)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE ${library} ${MDEDITOR_QT}::Test)
    mdeditor_configure_target(${name})
    add_test(NAME ${name} COMMAND ${name})
    # Тестам не нужен экран, поэтому они работают и там, где его нет,
    # например на сборочном сервере.
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 300
    )
endfunction()

# Конвертер Markdown.
mdeditor_add_test(tst_markdown mdeditor_core tst_markdown.cpp)

# Файлы и два экспорта.
mdeditor_add_test(tst_document mdeditor_core tst_document.cpp)

# Документ, который показывает предпросмотр и который печатает экспорт в PDF.
mdeditor_add_test(tst_rich_text mdeditor_core tst_rich_text.cpp)

# Окно программы.
mdeditor_add_test(tst_main_window mdeditor_gui tst_main_window.cpp dialog_script.h)

# Синхронизация прокрутки панелей окна.
mdeditor_add_test(tst_scroll_sync mdeditor_gui tst_scroll_sync.cpp)
