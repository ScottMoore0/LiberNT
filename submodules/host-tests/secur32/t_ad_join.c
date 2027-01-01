/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Samba 4 AD / FreeIPA CLDAP, Kerberos TCP framing, and GPO apply tests
 */

#include <hostcheck.h>
#include <string.h>
#include "krb5_codec.c"
#include "ad_join.c"

int main(void)
{
    AD_JOIN_SESSION Sess;
    uint8_t CldapBuf[256];
    uint8_t KrbDer[512];
    uint8_t KrbTcp[520];
    uint8_t SamEx[8] = { 23, 0, 0, 0, 0xFD, 0x03, 0x00, 0x00 }; /* Op=23, DS_KDC|DS_LDAP|DS_WRITABLE */
    uint32_t Op = 0, Flags = 0;
    size_t CldapLen, DerLen, TcpLen;

    AdJoinSessionInit(&Sess, "CORP.EXAMPLE.ORG", "WORKSTATION01$");
    HOST_CHECK(strcmp(Sess.Realm, "CORP.EXAMPLE.ORG") == 0);

    CldapLen = AdBuildCldapNetlogonPing("corp.example.org", 0x00000006U, CldapBuf, sizeof(CldapBuf));
    HOST_CHECK(CldapLen > 30U && CldapBuf[0] == 0x30U);
    HOST_CHECK(AdParseCldapSamLogonEx(SamEx, sizeof(SamEx), &Op, &Flags) == 1);
    HOST_CHECK(Op == AD_NETLOGON_SAM_LOGON_RESPONSE_EX && Flags == 0x03FDU);

    DerLen = Krb5EncodeAsReq("CORP.EXAMPLE.ORG", "WORKSTATION01$",
                             0x12345678U, KrbDer, sizeof(KrbDer));
    HOST_CHECK(DerLen > 40U);
    TcpLen = AdFrameKrb5TcpRecord(KrbDer, DerLen, KrbTcp, sizeof(KrbTcp));
    HOST_CHECK(TcpLen == DerLen + 4U);
    HOST_CHECK(((uint32_t)KrbTcp[2] << 8 | KrbTcp[3]) == DerLen);

    HOST_CHECK(AdRecordAppliedGpoEntry(&Sess, "Software\\Policies\\LiberNT\\System", "DisableTelemetry") == 1);
    HOST_CHECK(Sess.Stage == AD_JOIN_GPO_APPLIED && Sess.GpoEntriesApplied == 1U);

    HOST_CHECK_DONE();
}
