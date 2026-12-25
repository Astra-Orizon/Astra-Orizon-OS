#ifndef AEV_IOCTL_H
#define AEV_IOCTL_H
struct winsize {unsigned short ws_row,ws_col,ws_xpixel,ws_ypixel;};
#define TIOCGWINSZ 0xae01
int ioctl(int,unsigned long,...);
#endif
