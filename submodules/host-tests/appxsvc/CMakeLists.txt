# PROJECT:     LiberNT
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Build the package deployment service host tests
# COPYRIGHT:   Copyright 2026 LiberNT

host_c_test(NAME appxsvc.index SOURCE t_index.c COMPONENT appxsvc)
host_c_test(NAME appxsvc.manifest SOURCE t_manifest.c COMPONENT appxsvc
            INCLUDES ${LIBERNT_HOST_SOURCE_ROOT}/dll/win32/xmllite ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/wine)

host_c_test(NAME appxsvc.package_dependency SOURCE t_package_dependency.c)

host_c_test(NAME appxsvc.pri_parser SOURCE t_pri_parser.c)
host_c_test(NAME appxsvc.ipp_codec SOURCE t_ipp_codec.c)
host_c_test(NAME appxsvc.vt_parser SOURCE t_vt_parser.c)
host_c_test(NAME appxsvc.conpty_session SOURCE t_conpty_session.c)
host_c_test(NAME appxsvc.xaml_tree SOURCE t_xaml_tree.c)
host_c_test(NAME appxsvc.ipp_http SOURCE t_ipp_http.c)
host_c_test(NAME appxsvc.shell_snap_uia SOURCE t_shell_snap_uia.c)
