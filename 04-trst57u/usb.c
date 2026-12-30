#include <nsysuhs/uhs.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>
#include <stdalign.h>
#include <string.h>
#include <stdio.h>
#include "usb.h"

static alignas(64) unsigned char workspace[UHS_CONFIG_BUFFER_SIZE];
static alignas(64) unsigned char transfer[64];
static alignas(64) UhsInterfaceProfile profiles[8];
static UhsHandle handle;
static UhsConfig config;
static bool connected;
static uint32_t interface_handle;
static unsigned endpoint;
static const char *last_operation = "idle";
static int transferred;
static int requested;
static int current_chunk;

void trst57u_diagnostic(char *buffer, int size)
{
    if (size > 0) snprintf(buffer, (size_t)size, "%s, %d/%d bytes, req %d",
                           last_operation, transferred, requested, current_chunk);
}

static void interface_event(void *context, int32_t event, int32_t value)
{
    (void)context;
    (void)event;
    (void)value;
}

void trst57u_close(void)
{
    if (!connected) return;
    UhsAdministerEndpoint(&handle, interface_handle, UHS_ADMIN_EP_DISABLE, 1u << endpoint, 0, 0);
    UhsReleaseInterface(&handle, interface_handle, true);
    UhsClientClose(&handle);
    connected = false;
}

static int open_printer(void)
{
    UhsInterfaceFilter filter = {.match_params = MATCH_DEV_VID | MATCH_DEV_PID,
                                 .vid = 0x08a6, .pid = 0x000b};
    int result = -1;
    for (unsigned controller = 0; controller < 4; ++controller) {
        memset(&handle, 0, sizeof(handle));
        config = (UhsConfig){controller, workspace, sizeof(workspace)};
        last_operation = "open";
        int rc = UhsClientOpen(&handle, &config);
        if (rc < 0) { result = rc; continue; }
        last_operation = "query";
        int count = UhsQueryInterfaces(&handle, &filter, profiles, 8);
        if (count < 0) result = count;
        for (int i = 0; i < count && i < 8; ++i) {
            UhsInterfaceProfile *p = &profiles[i];
            for (int j = 0; j < 16; ++j) {
                UhsEndpointDescriptor *ep = &p->out_endpoints[j];
                if (ep->bDescriptorType != 5 || (ep->bmAttributes & 3) != 2 ||
                    UHSEndpointDirIsIn(ep) || !UHSEndpointGetNum(ep)) continue;
                last_operation = "acquire";
                rc = UhsAcquireInterface(&handle, p->if_handle, NULL, interface_event);
                if (rc < 0) { result = rc; break; }
                last_operation = "enable";
                rc = UhsAdministerEndpoint(&handle, p->if_handle, UHS_ADMIN_EP_ENABLE,
                                           UHSEndpointGetMask(ep), 1, sizeof(transfer));
                if (rc < 0) {
                    result = rc;
                    UhsReleaseInterface(&handle, p->if_handle, true);
                    break;
                }
                interface_handle = p->if_handle;
                endpoint = UHSEndpointGetNum(ep);
                connected = true;
                return 0;
            }
        }
        UhsClientClose(&handle);
    }
    return result;
}

int trst57u_send(const void *data, int length)
{
    transferred = 0;
    requested = length;
    current_chunk = 0;
    if (!data || length <= 0) return -1;
    if (!connected) {
        int rc = open_printer();
        if (rc < 0) return rc;
    }
    while (transferred < length) {
        current_chunk = length - transferred;
        if (current_chunk > (int)sizeof(transfer)) current_chunk = sizeof(transfer);
        memcpy(transfer, (const unsigned char *)data + transferred, current_chunk);
        last_operation = "bulk OUT";
        int rc = UhsSubmitBulkRequest(&handle, interface_handle, endpoint,
                                      ENDPOINT_TRANSFER_OUT, transfer, current_chunk, 5000);
        if (rc < 0 || (rc != 0 && rc != current_chunk)) {
            WHBLogPrintf("Bulk OUT: %d, %d/%d, request %d", rc, transferred, length, current_chunk);
            trst57u_close();
            return rc < 0 ? rc : -1;
        }
        transferred += current_chunk;
        if (transferred < length) OSSleepTicks(OSMillisecondsToTicks(2));
    }
    return transferred;
}
