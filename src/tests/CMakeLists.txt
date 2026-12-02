# SPDX-FileCopyrightText: 2007-2025 KDE Contributors
#
# SPDX-License-Identifier: GPL-2.0-or-later

set( EXECUTABLE_OUTPUT_PATH ${CMAKE_CURRENT_BINARY_DIR} )

find_package(Qt6Test CONFIG REQUIRED)
include(ECMAddTests)

# The tests share one build of the helper that fills a temporary folder. Like the tests, it keeps
# its assertions in release builds.
add_library(testdir STATIC testdir.cpp)
target_link_libraries(testdir PUBLIC Qt6::Core)
target_compile_definitions(testdir PRIVATE QT_FORCE_ASSERTS)

# KItemSetTest
ecm_add_test(kitemsettest.cpp LINK_LIBRARIES dolphinprivate Qt6::Test)

# KItemRangeTest
ecm_add_test(kitemrangetest.cpp LINK_LIBRARIES dolphinprivate Qt6::Test)

# KItemListSmoothScrollerTest
ecm_add_test(kitemlistsmoothscrollertest.cpp LINK_LIBRARIES dolphinprivate Qt6::Test)


# KItemListContainerTest
ecm_add_test(kitemlistcontainertest.cpp
TEST_NAME kitemlistcontainertest
LINK_LIBRARIES dolphinprivate Qt6::Test testdir)

# KItemListSelectionManagerTest
ecm_add_test(kitemlistselectionmanagertest.cpp LINK_LIBRARIES dolphinprivate Qt6::Test)

# KItemListControllerTest
ecm_add_test(kitemlistcontrollertest.cpp
TEST_NAME kitemlistcontrollertest
LINK_LIBRARIES dolphinprivate Qt6::Test testdir)

# KItemListControllerExpandTest
ecm_add_test(kitemlistcontrollerexpandtest.cpp
TEST_NAME kitemlistcontrollerexpandtest
LINK_LIBRARIES dolphinprivate Qt6::Test testdir)

# KFileItemListViewTest
ecm_add_test(kfileitemlistviewtest.cpp
TEST_NAME kfileitemlistviewtest
LINK_LIBRARIES dolphinprivate Qt6::Test testdir)

# KFileItemModelRolesUpdaterTest
ecm_add_test(kfileitemmodelrolesupdatertest.cpp
TEST_NAME kfileitemmodelrolesupdatertest
LINK_LIBRARIES dolphinprivate Qt6::Test testdir)

# DolphinItemListViewTest
ecm_add_test(dolphinitemlistviewtest.cpp
TEST_NAME dolphinitemlistviewtest
LINK_LIBRARIES dolphinprivate Qt6::Test testdir)

# DolphinViewTest
ecm_add_test(dolphinviewtest.cpp
TEST_NAME dolphinviewtest
LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test testdir)

# DolphinTabPageTest
ecm_add_test(dolphintabpagetest.cpp
TEST_NAME dolphintabpagetest
LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test testdir)

# KItemListRoleEditorTest
ecm_add_test(kitemlistroleeditortest.cpp
TEST_NAME kitemlistroleeditortest
LINK_LIBRARIES dolphinprivate Qt6::Test)

# MountPointObserverTest
ecm_add_test(mountpointobservertest.cpp
TEST_NAME mountpointobservertest
LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test)

# KFileItemModelTest
ecm_add_test(kfileitemmodeltest.cpp
TEST_NAME kfileitemmodeltest
LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test testdir)

# KFileItemModelBenchmark, not run automatically with `ctest` or `make test`
add_executable(kfileitemmodelbenchmark kfileitemmodelbenchmark.cpp)
target_link_libraries(kfileitemmodelbenchmark dolphinprivate Qt6::Test testdir)

# KItemListKeyboardSearchManagerTest
ecm_add_test(kitemlistkeyboardsearchmanagertest.cpp LINK_LIBRARIES dolphinprivate Qt6::Test)

# DolphinSearchBar
if (HAVE_BALOO)
    ecm_add_test(dolphinsearchbartest.cpp
    TEST_NAME dolphinsearchbartest
    LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test)
endif()

# DolphinQuery
if (HAVE_BALOO)
    ecm_add_test(dolphinquerytest.cpp
    TEST_NAME dolphinquerytest
    LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test)
endif()

# ViewPropertiesTest
ecm_add_test(viewpropertiestest.cpp
TEST_NAME viewpropertiestest
LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test KF6::FileMetaData testdir)

# DolphinMainWindowTest (requires a real window desktop; not reliable on Windows CI)
if(NOT WIN32)
    ecm_add_test(dolphinmainwindowtest.cpp ${CMAKE_SOURCE_DIR}/src/dolphin.qrc
    TEST_NAME dolphinmainwindowtest
    LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test testdir)
endif()

# DolphinColumnsViewTest
ecm_add_test(dolphincolumnsviewtest.cpp
TEST_NAME dolphincolumnsviewtest
LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test testdir)

# DolphinViewContainerTest
ecm_add_test(dolphinviewcontainertest.cpp
TEST_NAME dolphinviewcontainertest
LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test testdir)
# A drag runs its own event loop on the minimal platform. The offscreen platform ends it at once.
set_tests_properties(dolphinviewcontainertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=minimal")

# Copies of dolphinviewcontainertest that ctest runs in parallel, each with its own home, to catch
# the heap corruption seen on the FreeBSD CI. junk: freed memory reads 0x5a with jemalloc.
if(UNIX AND NOT APPLE)
    set(DOLPHIN_STRESS_COPIES 40 CACHE STRING "Copies of dolphinviewcontainertest for each stress variant")
    foreach(variant plain junk nokiothreads)
        foreach(copy RANGE 1 ${DOLPHIN_STRESS_COPIES})
            set(name dolphinviewcontainertest_${variant}_${copy})
            set(home ${CMAKE_CURRENT_BINARY_DIR}/stress/${name})
            add_test(NAME ${name}
                COMMAND sh -c "rm -rf \"$0\" && mkdir -p \"$0\" && exec \"$1\"" ${home} $<TARGET_FILE:dolphinviewcontainertest>)
            set(environment "QT_QPA_PLATFORM=minimal" "HOME=${home}")
            if(variant STREQUAL "junk")
                list(APPEND environment "MALLOC_CONF=junk:true,abort_conf:true")
            elseif(variant STREQUAL "nokiothreads")
                list(APPEND environment "KIO_ENABLE_WORKER_THREADS=0")
            endif()
            set_tests_properties(${name} PROPERTIES ENVIRONMENT "${environment}")
        endforeach()
    endforeach()
endif()

# DragAndDropHelperTest
ecm_add_test(draganddrophelpertest.cpp LINK_LIBRARIES dolphinprivate Qt6::Test)

# ServiceMenuShortcutManagerTest (depends on the KIO service-menu shortcut API)
if(KF6KIO_VERSION VERSION_GREATER_EQUAL "6.24.0")
    ecm_add_test(servicemenushortcutmanagertest.cpp LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test)
endif()

# Lint: forbid bare QTest::qWait() in test sources without an // UNAVOIDABLE: justification.
# Every unavoidable delay must carry a comment explaining why no signal-based wait is possible.
# Requires bash; not run on Windows.
if(NOT WIN32)
add_test(
    NAME no_bare_qwait_in_tests
    COMMAND bash -c
        "result=\$(grep -rn 'qWait(' '${CMAKE_CURRENT_SOURCE_DIR}' --include='*.cpp' | grep -v '//.*UNAVOIDABLE:'); \
         if [ -n \"\$result\" ]; then \
             echo ''; \
             echo 'LINT FAILURE: bare QTest::qWait(N) found in test sources.'; \
             echo ''; \
             echo 'Why this is forbidden:'; \
             echo '  qWait(N) is a fixed-time sleep. On slow CI machines the delay may be'; \
             echo '  too short, causing sporadic failures unrelated to the code under test.'; \
             echo ''; \
             echo 'How to fix it:'; \
             echo '  Replace with a signal-based wait:'; \
             echo '    QTRY_COMPARE(someValue, expected);          // polls up to 5 s'; \
             echo '    QTRY_VERIFY(someCondition);                 // polls up to 5 s'; \
             echo '    QVERIFY(signalSpy.wait(5000));              // waits for a signal'; \
             echo '    QVERIFY(QTest::qWaitFor([&]{ ... }, 5000)); // waits for a lambda'; \
             echo ''; \
             echo '  If no signal or pollable condition exists, add // UNAVOIDABLE: <reason>'; \
             echo '  on the same line to suppress this check and document why.'; \
             echo ''; \
             echo 'Offending lines:'; \
             echo \"\$result\"; \
             exit 1; \
         fi"
)
endif()

# Smoke test: launch Dolphin, verify it starts without crashing, then quit.
if(NOT WIN32)
    add_test(NAME dolphin_smoketest COMMAND "$<TARGET_FILE:dolphin>" --self-test --new-window)
    set_tests_properties(dolphin_smoketest PROPERTIES TIMEOUT 30)
endif()

# PlacesPanelTest
ecm_add_test(placespaneltest.cpp
    TEST_NAME placespaneltest
    LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test)

# FoldersPanelTest
ecm_add_test(folderspaneltest.cpp
    TEST_NAME folderspaneltest
    LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test testdir)

# The information panel is built only where Baloo is, and so are the tests of it.
if(HAVE_BALOO)
    # PixmapViewerTest
    ecm_add_test(pixmapviewertest.cpp
        TEST_NAME pixmapviewertest
        LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test)

    # InformationPanelContentTest
    ecm_add_test(informationpanelcontenttest.cpp
        TEST_NAME informationpanelcontenttest
        LINK_LIBRARIES dolphinprivate dolphinstatic Qt6::Test)
endif()

# The test uses XDG_DATA_HOME, while Qt uses the native data directory on macOS.
if(TARGET servicemenuinstaller AND NOT APPLE)
    ecm_add_test(servicemenuinstallertest.cpp LINK_LIBRARIES Qt6::Test)
    target_compile_definitions(servicemenuinstallertest PRIVATE
        CMAKE_COMMAND_PATH="${CMAKE_COMMAND}"
        SERVICEMENUINSTALLER_PATH="$<TARGET_FILE:servicemenuinstaller>"
    )
    add_dependencies(servicemenuinstallertest servicemenuinstaller)
endif()

# MoveToNewFolderItemActionTest
ecm_add_test(movetonewfolderitemactiontest.cpp ../itemactions/movetonewfolderitemaction.cpp
TEST_NAME movetonewfolderitemactiontest
LINK_LIBRARIES Qt6::Test KF6::I18n KF6::KIOCore KF6::KIOWidgets KF6::KIOFileWidgets)

# The tests that ecm_add_test() builds share their flags, QT_FORCE_ASSERTS among them, so they
# reuse the precompiled headers of one of them.
target_precompile_headers(kitemsettest PRIVATE ${DOLPHIN_PRECOMPILED_HEADERS} <QSignalSpy> <QTest>)
get_property(dolphin_tests DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(dolphin_test ${dolphin_tests})
    get_target_property(dolphin_test_libraries ${dolphin_test} LINK_LIBRARIES)
    get_target_property(dolphin_test_definitions ${dolphin_test} COMPILE_DEFINITIONS)
    if(NOT dolphin_test STREQUAL "kitemsettest"
            AND "dolphinprivate" IN_LIST dolphin_test_libraries
            AND "QT_FORCE_ASSERTS" IN_LIST dolphin_test_definitions)
        target_precompile_headers(${dolphin_test} REUSE_FROM kitemsettest)
    endif()
endforeach()

# The Windows CI has no desktop, so a window of the windows platform is never exposed there.
if(WIN32)
    set_property(TEST dolphinitemlistviewtest dolphinviewtest kitemlistroleeditortest folderspaneltest dolphincolumnsviewtest
        APPEND PROPERTY ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
