# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     timedate.cpl analog clock regression tests
# COPYRIGHT:   Copyright 2027 LiberNT

add_executable(timedate_clock_settime t_clock_settime.c)
target_compile_options(timedate_clock_settime PRIVATE -fshort-wchar)
target_include_directories(timedate_clock_settime PRIVATE ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/dll/cpl/timedate)
target_link_libraries(timedate_clock_settime PRIVATE m)
add_test(NAME timedate.clock_settime COMMAND timedate_clock_settime)
add_executable(timedate_clock_defwndproc t_clock_defwndproc.c)
target_compile_options(timedate_clock_defwndproc PRIVATE -fshort-wchar)
target_include_directories(timedate_clock_defwndproc PRIVATE ${LIBERNT_HOST_SOURCE_ROOT} ${LIBERNT_HOST_SOURCE_ROOT}/dll/cpl/timedate)
target_link_libraries(timedate_clock_defwndproc PRIVATE m)
add_test(NAME timedate.clock_defwndproc COMMAND timedate_clock_defwndproc)
