/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify RFC 2782 SRV DC selection and MS-ADTS CLDAP parsing for Samba AD / FreeIPA
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "base/services/netlogon/discovery.c"
#include <hostcheck.h>

static size_t PutLabel(uint8_t *b, size_t p, const char *s)
{
    size_t n = strlen(s);
    b[p++] = (uint8_t)n;
    memcpy(b + p, s, n);
    return p + n;
}

int main(void)
{
    char Query[256];
    NL_SRV_RECORD Recs[3] = {
        { 20, 100, 389, "dc2.corp.example" },
        { 10, 50,  389, "dc1.corp.example" },
        { 10, 200, 389, "dc0.corp.example" },
    };

    /* 1. DNS SRV query formatting for Samba AD DC & FreeIPA Kerberos */
    HOST_CHECK(NlBuildDcSrvQueryName("corp.example", NULL, 0, Query, sizeof(Query)) > 0);
    HOST_CHECK(strcmp(Query, "_ldap._tcp.dc._msdcs.corp.example") == 0);
    HOST_CHECK(NlBuildDcSrvQueryName("corp.example", "HQ", 0, Query, sizeof(Query)) > 0);
    HOST_CHECK(strcmp(Query, "_ldap._tcp.HQ._sites.dc._msdcs.corp.example") == 0);
    HOST_CHECK(NlBuildDcSrvQueryName("corp.example", NULL, 1, Query, sizeof(Query)) > 0);
    HOST_CHECK(strcmp(Query, "_kerberos._tcp.corp.example") == 0);

    /* 2. Priority / weight selection */
    HOST_CHECK(NlSelectBestSrvRecord(Recs, 3) == 2);

    /* 3. MS-ADTS CLDAP SamLogonEx response with RFC 1035 compression pointer */
    {
        uint8_t Pkt[256];
        size_t p = 0, ForestOff, SiteOff;
        NL_CLDAP_DC_INFO Info;

        memset(Pkt, 0, sizeof(Pkt));
        Pkt[0] = NL_CLDAP_OPCODE_SAM_LOGON_RESPONSE_EX; /* Opcode=23 */
        Pkt[4] = 0xFD; /* DS_PDC_FLAG | DS_GC_FLAG | DS_LDAP_FLAG | DS_KDC_FLAG ... */
        p = 24;
        ForestOff = p;
        p = PutLabel(Pkt, p, "corp"); p = PutLabel(Pkt, p, "example"); Pkt[p++] = 0;
        /* DomainName -> compression pointer to ForestOff */
        Pkt[p++] = 0xC0; Pkt[p++] = (uint8_t)ForestOff;
        /* HostName = dc0.<ptr to ForestOff> */
        p = PutLabel(Pkt, p, "dc0"); Pkt[p++] = 0xC0; Pkt[p++] = (uint8_t)ForestOff;
        /* NetbiosDomain, NetbiosHost, User (empty) */
        p = PutLabel(Pkt, p, "CORP"); Pkt[p++] = 0;
        p = PutLabel(Pkt, p, "DC0"); Pkt[p++] = 0;
        Pkt[p++] = 0;
        /* DcSiteName, ClientSiteName (ptr to DcSiteName) */
        SiteOff = p;
        p = PutLabel(Pkt, p, "Default-First-Site"); Pkt[p++] = 0;
        Pkt[p++] = 0xC0; Pkt[p++] = (uint8_t)SiteOff;

        HOST_CHECK(NlParseCldapSamLogonEx(Pkt, p, &Info) == 1);
        HOST_CHECK(strcmp(Info.ForestName, "corp.example") == 0);
        HOST_CHECK(strcmp(Info.DomainName, "corp.example") == 0);
        HOST_CHECK(strcmp(Info.HostName, "dc0.corp.example") == 0);
        HOST_CHECK(strcmp(Info.NetbiosDomain, "CORP") == 0);
        HOST_CHECK(strcmp(Info.DcSiteName, "Default-First-Site") == 0);
        HOST_CHECK(strcmp(Info.ClientSiteName, "Default-First-Site") == 0);

        /* Compression pointer loop rejected safely */
        Pkt[ForestOff] = 0xC0; Pkt[ForestOff + 1] = (uint8_t)ForestOff;
        HOST_CHECK(NlParseCldapSamLogonEx(Pkt, p, &Info) == 0);
    }

    return HOST_CHECK_DONE();
}
