#define STANDALONE
#include <apitest.h>

extern void func_GuardRect(void);
extern void func_TextInput(void);
extern void func_UnpackagedWinUI3(void);

const struct test winetest_testlist[] =
{
    { "GuardRect", func_GuardRect },
    { "TextInput", func_TextInput },
    { "UnpackagedWinUI3", func_UnpackagedWinUI3 },

    { 0, 0 }
};
