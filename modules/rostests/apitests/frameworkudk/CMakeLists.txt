include_directories(${LIBERNT_SOURCE_DIR}/dll/win32/windows.ui.xaml ${LIBERNT_SOURCE_DIR}/dll/win32/microsoft.internal.frameworkudk.system)
add_executable(frameworkudk_apitest GuardRect.c TextInput.c UnpackagedWinUI3.c testlist.c
    ${LIBERNT_SOURCE_DIR}/dll/win32/microsoft.internal.frameworkudk.system/pri_parser.c
    ${LIBERNT_SOURCE_DIR}/dll/win32/windows.ui.xaml/xaml_tree.c
    ${LIBERNT_SOURCE_DIR}/dll/win32/windows.ui.xaml/xaml_controls.c
    ${LIBERNT_SOURCE_DIR}/dll/win32/windows.ui.xaml/xaml_islands.c)
set_module_type(frameworkudk_apitest win32cui)
add_importlibs(frameworkudk_apitest combase d2d1 d3d11 ole32 user32 msvcrt kernel32)
add_rostests_file(TARGET frameworkudk_apitest)
