host_c_test(NAME mup.driver SOURCE t_driver.c COMPONENT mup)
host_c_test(NAME mup.provider_search SOURCE t_provider_search.c COMPONENT mup)

add_executable(mup_smb3_negotiate t_smb3_negotiate.c)
target_include_directories(mup_smb3_negotiate PRIVATE ${LIBERNT_HOST_SOURCE_ROOT})
target_compile_options(mup_smb3_negotiate PRIVATE -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer)
target_link_options(mup_smb3_negotiate PRIVATE -fsanitize=address,undefined)
add_test(NAME mup.smb3_negotiate COMMAND mup_smb3_negotiate)
