# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Print spooler PDF 1.4 writer and IPP Everywhere attribute parser tests
# COPYRIGHT:   Copyright 2026 LiberNT

add_executable(spoolss_pdf_and_ipp t_pdf_and_ipp.c)
target_include_directories(spoolss_pdf_and_ipp PRIVATE
    ${LIBERNT_HOST_SOURCE_ROOT}
    ${LIBERNT_HOST_SOURCE_ROOT}/subsystems/win/win32k/printing/base/spoolss)
target_compile_options(spoolss_pdf_and_ipp PRIVATE -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer)
target_link_options(spoolss_pdf_and_ipp PRIVATE -fsanitize=address,undefined)
add_test(NAME spoolss.pdf_and_ipp COMMAND spoolss_pdf_and_ipp)
