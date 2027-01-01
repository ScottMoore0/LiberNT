#define STANDALONE
#include <apitest.h>

extern void func_PackageIdentity(void);

const struct test winetest_testlist[] =
{
    { "PackageIdentity", func_PackageIdentity },
    { 0, 0 }
};
