#ifndef AEV_TERMIOS_H
#define AEV_TERMIOS_H
#include <sys/types.h>
typedef unsigned int tcflag_t;
typedef unsigned int speed_t;
typedef unsigned char cc_t;
#define NCCS 16
#define ICRNL 1u
#define ECHO 1u
#define ICANON 2u
#define ISIG 4u
#define ECHOE 8u
#define ECHONL 16u
#define CS8 3u
#define CREAD 4u
#define VINTR 0
#define VERASE 1
#define VKILL 2
#define VEOF 3
#define VMIN 4
#define VTIME 5
#define TCSANOW 0
#define TCSADRAIN 1
#define TCSAFLUSH 2
#define TCIFLUSH 0
#define TCOFLUSH 1
#define TCIOFLUSH 2
struct termios {tcflag_t c_iflag,c_oflag,c_cflag,c_lflag;cc_t c_cc[NCCS];};
int tcgetattr(int,struct termios *);
int tcsetattr(int,int,const struct termios *);
int tcflush(int,int);
#define CSIZE 3u
#define CS5 0u
#define CS6 1u
#define CS7 2u
#define PARENB 8u
#define PARODD 16u
#define CSTOPB 32u
#define HUPCL 64u
#define CLOCAL 128u
#define IGNBRK 2u
#define BRKINT 4u
#define IGNPAR 8u
#define PARMRK 16u
#define INPCK 32u
#define ISTRIP 64u
#define INLCR 128u
#define IGNCR 256u
#define IXON 512u
#define IXOFF 1024u
#define IXANY 2048u
#define OPOST 1u
#define ONLCR 2u
#define ECHOK 32u
#define IEXTEN 64u
#define NOFLSH 128u
#define TOSTOP 256u
#define ECHOCTL 512u
#define VQUIT 6
#define VSTART 7
#define VSTOP 8
#define VSUSP 9
#define VEOL 10
#define VEOL2 11
#define VREPRINT 12
#define VWERASE 13
#define VLNEXT 14
#define VDISCARD 15
#define _POSIX_VDISABLE 0
#define B0 0
#define B9600 9600
#define B115200 115200
speed_t cfgetispeed(const struct termios *);
speed_t cfgetospeed(const struct termios *);
int cfsetispeed(struct termios *,speed_t);
int cfsetospeed(struct termios *,speed_t);
#endif
