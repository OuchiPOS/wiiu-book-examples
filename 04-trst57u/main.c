#include "receipt.h"
#include <errno.h>
#include "usb.h"
#include <stdbool.h>
#include <vpad/input.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>
#include <whb/sdcard.h>
#include <stdalign.h>

static alignas(64) unsigned char cut_command[] = {0x1b, 0x69}; // TRST57U.dll CutPaper(100): ESC i
static alignas(64) char payload[1024];
int main(void)
{
    WHBProcInit();
    WHBLogConsoleInit();
    bool mounted = WHBMountSdCard();
    int length = -1;
    if (mounted) {
        char path[256];
        snprintf(path, sizeof(path), "%s/wiiu/apps/trst57u/transaction.txt", WHBGetSdCardMountPath());
        FILE *transaction = fopen(path, "rb");
        if (transaction) {
            length = read_transaction(transaction, payload, sizeof(payload));
            if (length > 0) WHBLogPrintf("Sample transaction: %d bytes", length);
            fclose(transaction);
        } else if (errno == ENOENT) {
            char message[36] = "Hello from Wii U";
            snprintf(path, sizeof(path), "%s/wiiu/apps/trst57u/message.txt", WHBGetSdCardMountPath());
            FILE *input = fopen(path, "rb");
            bool valid = false;
            if (input) {
                size_t n = fread(message, 1, sizeof(message), input);
                valid = !ferror(input) && n < sizeof(message);
                fclose(input);
                if (n && message[n-1] == '\n') --n;
                if (n && message[n-1] == '\r') --n;
                valid = valid && n > 0 && n <= 32;
                for (size_t i = 0; valid && i < n; ++i)
                    valid = message[i] >= ' ' && message[i] <= '~';
                if (valid) message[n] = 0;
            } else {
                valid = errno == ENOENT;
            }
            snprintf(path, sizeof(path), "%s/wiiu/apps/trst57u/receipt.rts", WHBGetSdCardMountPath());
            FILE *file = fopen(path, "rb");
            if (file) {
                if (valid) length = render_receipt(file, message, payload);
                fclose(file);
            }
            if (length > 0) WHBLogPrintf("Print: %s", message);
            if (!valid) WHBLogPrintf("message.txt needs one ASCII line (1-32 chars).");
        }
    }
    WHBLogPrintf(length > 0 ? "Connect TRST57U and press A to send." :
                              "Cannot load receipt or message from SD.");
    WHBLogPrintf("X: cut paper");
    while (WHBProcIsRunning()) {
        VPADStatus pad;
        VPADReadError error;
        if (VPADRead(VPAD_CHAN_0, &pad, 1, &error) == 1 &&
            error == VPAD_READ_SUCCESS) {
            if ((pad.trigger & VPAD_BUTTON_A) && length > 0)
                trst57u_send(payload, length);
            else if (pad.trigger & VPAD_BUTTON_X)
                trst57u_send(cut_command, sizeof(cut_command));
        }
        WHBLogConsoleDraw();
    }
    trst57u_close();
    if (mounted) WHBUnmountSdCard();
    WHBLogConsoleFree();
    WHBProcShutdown();
    return 0;
}
