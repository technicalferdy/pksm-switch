// What the C# side can't do by itself on the Switch: write to the SD card, and wait for a button.
#include <stdio.h>
#include <sys/stat.h>
#include <switch.h>
void console_update();
void pk_save(const unsigned char* data, int size)
{
    mkdir("sdmc:/switch/pksm", 0777);
    FILE* f = fopen("sdmc:/switch/pksm/pkhex-test.txt", "wb"); if (!f) return;
    fwrite(data, 1, size, f); fclose(f);
}
void pk_wait(void)
{
    PadState pad; padConfigureInput(1, HidNpadStyleSet_NpadStandard); padInitializeDefault(&pad);
    while (appletMainLoop()) { padUpdate(&pad); if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break; console_update(); }
}
