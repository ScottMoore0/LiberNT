#define STANDALONE
#include <apitest.h>

extern void func_ActivationFilter(void);
extern void func_RestrictedErrorInfo(void);
extern void func_RoActivation(void);

const struct test winetest_testlist[] =
{
    { "ActivationFilter", func_ActivationFilter },
    { "RestrictedErrorInfo", func_RestrictedErrorInfo },
    { "RoActivation", func_RoActivation },
    { 0, 0 }
};
