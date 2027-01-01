add_executable(dynamic_island_tests
    main.cpp
    AdhkarTests.cpp
    AnimationTests.cpp
    DemoAudioTests.cpp
    DailyTests.cpp
    LayoutTests.cpp
    MapViewTests.cpp
    MediaTests.cpp
    MonitorTests.cpp
    PanelTests.cpp
    PrayerTests.cpp
    ReminderTests.cpp
    ResourceTests.cpp
    ScheduleTests.cpp
    SettingsModelTests.cpp
    SettingsViewTests.cpp
    SettingsTests.cpp
    ToastTests.cpp
)

add_dependencies(dynamic_island_tests adhan_demos)
target_link_libraries(dynamic_island_tests PRIVATE dynamic_island_core)
dynamic_island_set_warnings(dynamic_island_tests)

add_test(NAME unit_tests COMMAND dynamic_island_tests)
