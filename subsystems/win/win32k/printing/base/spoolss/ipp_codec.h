/*
 * PROJECT:     LiberNT Print Spooler (spoolss.dll)
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Clean-room RFC 8010/8011 IPP Everywhere 2.0 request encoder & response decoder
 */

#ifndef LIBERNT_IPP_CODEC_H
#define LIBERNT_IPP_CODEC_H

#include <stdint.h>
#include <stddef.h>

#define IPP_OP_PRINT_JOB             0x0002U
#define IPP_OP_VALIDATE_JOB          0x0004U
#define IPP_OP_CANCEL_JOB            0x0008U
#define IPP_OP_GET_PRINTER_ATTRS     0x000BU

#define IPP_STATUS_OK                0x0000U

#define IPP_TAG_OPERATION_ATTRS      0x01U
#define IPP_TAG_END_OF_ATTRS         0x03U
#define IPP_TAG_INTEGER              0x21U
#define IPP_TAG_NAME_WITHOUT_LANG    0x42U
#define IPP_TAG_KEYWORD              0x44U
#define IPP_TAG_URI                  0x45U
#define IPP_TAG_CHARSET              0x47U
#define IPP_TAG_NATURAL_LANG         0x48U
#define IPP_TAG_MIME_MEDIA_TYPE      0x49U

typedef struct _IPP_RESPONSE_HDR
{
    uint8_t  VersionMajor;
    uint8_t  VersionMinor;
    uint16_t StatusCode;
    uint32_t RequestId;
} IPP_RESPONSE_HDR;

size_t IppEncodeRequest(uint16_t OperationId, uint32_t RequestId,
                        const char *PrinterUri, const char *JobName,
                        const char *DocFormat, uint8_t *OutBuf, size_t OutCap);
int IppDecodeResponseHeader(const uint8_t *Data, size_t Len, IPP_RESPONSE_HDR *Out);


#define IPP_TAG_JOB_ATTRS            0x02U
#define IPP_TAG_PRINTER_ATTRS        0x04U
#define IPP_TAG_ENUM                 0x23U
#define IPP_TAG_TEXT_WITHOUT_LANG    0x41U

typedef struct _IPP_PARSED_ATTRS
{
    IPP_RESPONSE_HDR Header;
    int32_t  JobId;
    int32_t  JobState;
    int32_t  PrinterState;
    int      SupportsPdf;
    int      SupportsPwgRaster;
    uint32_t AttributeCount;
    char     StatusMessage[64];
    char     PrinterName[64];
} IPP_PARSED_ATTRS;

int IppParseResponseAttributes(const uint8_t *Data, size_t Len, IPP_PARSED_ATTRS *Out);

#endif /* LIBERNT_IPP_CODEC_H */
