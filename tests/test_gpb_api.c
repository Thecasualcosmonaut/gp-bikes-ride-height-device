#include "gpb_api.h"
#include "tiny_test.h"
#include <stddef.h>

int main(void)
{
    /* Measured from PiBoSo's data v12 example with MSVC x64. */
    CHECK(sizeof(SPluginsBikeData_t) == 256);
    CHECK(offsetof(SPluginsBikeData_t, m_fSpeedometer) == 20);
    CHECK(offsetof(SPluginsBikeData_t, m_afSuspLength[1]) == 132);
    CHECK(offsetof(SPluginsBikeData_t, m_iCrashed) == 144);
    CHECK(offsetof(SPluginsBikeData_t, m_fThrottle) == 156);
    CHECK(offsetof(SPluginsBikeData_t, m_fFrontBrake) == 160);
    CHECK(offsetof(SPluginsBikeData_t, m_iTractionControl) == 236);
    CHECK(offsetof(SPluginsBikeData_t, m_fRiderLRLean) == 252);

    CHECK(offsetof(SPluginQuad_t, m_aafPos) == 0);
    CHECK(offsetof(SPluginQuad_t, m_iSprite) == 32);
    /* The SDK uses unsigned long, which is wider on LP64 test hosts. */
    CHECK(offsetof(SPluginQuad_t, m_ulColor) == (sizeof(unsigned long) == 4 ? 36 : 40));
    CHECK(sizeof(SPluginQuad_t) == (sizeof(unsigned long) == 4 ? 40 : 48));
    TEST_SUMMARY();
}
