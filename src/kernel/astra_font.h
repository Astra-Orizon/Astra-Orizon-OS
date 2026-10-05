/* Embedded Astra bitmap font supplied as native 9x16 glyph rows. */
#ifndef ASTRA_FONT_H
#define ASTRA_FONT_H
#define ASTRA_FONT_WIDTH 9
#define ASTRA_FONT_HEIGHT 16
static unsigned short astra_font_row(char c,int r){
    if(r<0||r>15)return 0;
    switch(c){
    case '!':{unsigned short f[]={0,0,16,16,16,16,16,16,16,16,0,16,16,0,0,0};return f[r];}
    case '"':{unsigned short f[]={0,0,108,108,108,0,0,0,0,0,0,0,0,0,0,0};return f[r];}
    case '#':{unsigned short f[]={0,0,0,52,52,52,254,52,36,44,254,44,44,44,0,0};return f[r];}
    case '$':{unsigned short f[]={0,16,16,124,214,208,240,124,22,22,214,124,16,16,0,0};return f[r];}
    case '%':{unsigned short f[]={0,0,102,246,156,248,120,16,60,62,114,222,204,0,0,0};return f[r];}
    case '&':{unsigned short f[]={0,0,56,108,76,76,120,48,112,216,140,206,126,0,0,0};return f[r];}
    case '\'':{unsigned short f[]={0,0,16,16,16,16,0,0,0,0,0,0,0,0,0,0};return f[r];}
    case '(':{unsigned short f[]={0,0,24,24,48,32,32,96,96,96,32,32,48,24,24,0};return f[r];}
    case ')':{unsigned short f[]={0,0,48,48,24,8,8,12,12,12,8,8,24,48,48,0};return f[r];}
    case '*':{unsigned short f[]={0,0,0,16,16,124,56,124,16,16,0,0,0,0,0,0};return f[r];}
    case '+':{unsigned short f[]={0,0,0,0,0,16,16,16,254,16,16,16,0,0,0,0};return f[r];}
    case ',':{unsigned short f[]={0,0,0,0,0,0,0,0,0,0,0,16,16,48,32,0};return f[r];}
    case '-':{unsigned short f[]={0,0,0,0,0,0,0,0,124,0,0,0,0,0,0,0};return f[r];}
    case '.':{unsigned short f[]={0,0,0,0,0,0,0,0,0,0,0,16,16,0,0,0};return f[r];}
    case '/':{unsigned short f[]={0,0,6,4,12,12,24,24,16,48,32,96,64,192,0,0};return f[r];}
    case '0':{unsigned short f[]={0,0,56,108,206,206,154,146,178,230,230,108,56,0,0,0};return f[r];}
    case '1':{unsigned short f[]={0,0,16,48,112,16,16,16,16,16,16,16,124,0,0,0};return f[r];}
    case '2':{unsigned short f[]={0,0,124,238,198,130,134,6,12,24,48,96,254,0,0,0};return f[r];}
    case '3':{unsigned short f[]={0,0,124,206,134,6,6,28,14,2,130,198,124,0,0,0};return f[r];}
    case '4':{unsigned short f[]={0,0,8,28,28,60,108,108,204,254,12,12,8,0,0,0};return f[r];}
    case '5':{unsigned short f[]={0,0,254,192,192,192,192,252,70,2,2,198,124,0,0,0};return f[r];}
    case '6':{unsigned short f[]={0,0,56,108,196,128,252,238,198,130,198,238,124,0,0,0};return f[r];}
    case '7':{unsigned short f[]={0,0,254,6,6,12,12,8,24,24,48,48,32,0,0,0};return f[r];}
    case '8':{unsigned short f[]={0,0,124,108,198,198,198,124,254,130,130,198,124,0,0,0};return f[r];}
    case '9':{unsigned short f[]={0,0,124,238,198,130,198,238,126,2,70,108,56,0,0,0};return f[r];}
    case ':':{unsigned short f[]={0,0,0,0,0,0,0,0,16,16,0,16,16,0,0,0};return f[r];}
    case ';':{unsigned short f[]={0,0,0,0,0,0,0,0,16,16,0,16,16,48,32,0};return f[r];}
    case '<':{unsigned short f[]={0,0,0,0,0,12,24,48,96,48,24,12,0,0,0,0};return f[r];}
    case '=':{unsigned short f[]={0,0,0,0,0,0,0,254,0,0,254,0,0,0,0,0};return f[r];}
    case '>':{unsigned short f[]={0,0,0,0,0,96,48,24,12,24,48,96,0,0,0,0};return f[r];}
    case '?':{unsigned short f[]={0,0,124,238,198,134,6,12,24,16,0,16,16,0,0,0};return f[r];}
    case '@':{unsigned short f[]={0,0,56,124,198,130,443,447,495,447,447,134,192,120,56,0};return f[r];}
    case 'A':{unsigned short f[]={0,0,16,56,56,56,40,108,124,124,198,198,130,0,0,0};return f[r];}
    case 'B':{unsigned short f[]={0,0,252,134,134,134,134,252,134,130,130,134,252,0,0,0};return f[r];}
    case 'C':{unsigned short f[]={0,0,60,108,70,192,192,192,192,192,70,108,60,0,0,0};return f[r];}
    case 'D':{unsigned short f[]={0,0,248,140,134,134,130,130,130,134,134,140,248,0,0,0};return f[r];}
    case 'E':{unsigned short f[]={0,0,254,128,128,128,128,252,128,128,128,128,254,0,0,0};return f[r];}
    case 'F':{unsigned short f[]={0,0,254,128,128,128,128,252,128,128,128,128,128,0,0,0};return f[r];}
    case 'G':{unsigned short f[]={0,0,56,108,198,192,128,158,130,198,198,108,56,0,0,0};return f[r];}
    case 'H':{unsigned short f[]={0,0,130,130,130,130,130,254,130,130,130,130,130,0,0,0};return f[r];}
    case 'I':{unsigned short f[]={0,0,124,16,16,16,16,16,16,16,16,16,124,0,0,0};return f[r];}
    case 'J':{unsigned short f[]={0,0,2,2,2,2,2,2,2,2,66,102,60,0,0,0};return f[r];}
    case 'K':{unsigned short f[]={0,0,134,142,156,184,240,240,216,136,140,134,130,0,0,0};return f[r];}
    case 'L':{unsigned short f[]={0,0,128,128,128,128,128,128,128,128,128,128,254,0,0,0};return f[r];}
    case 'M':{unsigned short f[]={0,0,130,198,198,238,186,186,146,130,130,130,130,0,0,0};return f[r];}
    case 'N':{unsigned short f[]={0,0,130,194,226,226,178,146,154,142,142,134,130,0,0,0};return f[r];}
    case 'O':{unsigned short f[]={0,0,56,108,198,198,130,130,130,198,198,108,56,0,0,0};return f[r];}
    case 'P':{unsigned short f[]={0,0,252,134,130,130,130,134,252,128,128,128,128,0,0,0};return f[r];}
    case 'Q':{unsigned short f[]={0,0,56,108,198,198,130,130,130,198,222,108,62,2,0,0};return f[r];}
    case 'R':{unsigned short f[]={0,0,252,134,130,130,130,134,252,152,140,134,130,0,0,0};return f[r];}
    case 'S':{unsigned short f[]={0,0,124,198,128,128,192,124,14,2,2,198,124,0,0,0};return f[r];}
    case 'T':{unsigned short f[]={0,0,254,16,16,16,16,16,16,16,16,16,16,0,0,0};return f[r];}
    case 'U':{unsigned short f[]={0,0,130,130,130,130,130,130,130,130,198,238,124,0,0,0};return f[r];}
    case 'V':{unsigned short f[]={0,0,130,198,198,68,68,108,40,56,56,56,16,0,0,0};return f[r];}
    case 'W':{unsigned short f[]={0,0,130,130,198,198,214,254,124,124,108,108,108,0,0,0};return f[r];}
    case 'X':{unsigned short f[]={0,0,130,198,108,108,56,56,56,108,108,198,130,0,0,0};return f[r];}
    case 'Y':{unsigned short f[]={0,0,130,198,108,40,56,16,16,16,16,16,16,0,0,0};return f[r];}
    case 'Z':{unsigned short f[]={0,0,254,6,12,12,24,16,48,96,96,192,254,0,0,0};return f[r];}
    case '[':{unsigned short f[]={0,60,60,32,32,32,32,32,32,32,32,32,32,32,60,0};return f[r];}
    case '\\':{unsigned short f[]={0,0,192,64,96,96,48,48,16,24,8,12,4,6,0,0};return f[r];}
    case ']':{unsigned short f[]={0,120,120,8,8,8,8,8,8,8,8,8,8,8,120,0};return f[r];}
    case '^':{unsigned short f[]={0,0,16,56,108,198,0,0,0,0,0,0,0,0,0,0};return f[r];}
    case '_':{unsigned short f[]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,511,0};return f[r];}
    case '`':{unsigned short f[]={0,0,32,48,24,0,0,0,0,0,0,0,0,0,0,0};return f[r];}
    case 'a':{unsigned short f[]={0,0,0,0,0,124,204,198,126,206,134,206,126,0,0,0};return f[r];}
    case 'b':{unsigned short f[]={0,0,128,128,128,252,236,198,130,130,198,236,252,0,0,0};return f[r];}
    case 'c':{unsigned short f[]={0,0,0,0,0,60,102,192,192,192,192,102,60,0,0,0};return f[r];}
    case 'd':{unsigned short f[]={0,0,2,2,2,126,110,198,130,130,198,110,126,0,0,0};return f[r];}
    case 'e':{unsigned short f[]={0,0,0,0,0,124,108,198,254,254,192,108,124,0,0,0};return f[r];}
    case 'f':{unsigned short f[]={0,0,30,48,32,252,32,32,32,32,32,32,32,0,0,0};return f[r];}
    case 'g':{unsigned short f[]={0,0,0,0,0,126,110,198,130,130,198,110,126,198,124,0};return f[r];}
    case 'h':{unsigned short f[]={0,0,128,128,128,252,238,198,130,130,130,130,130,0,0,0};return f[r];}
    case 'i':{unsigned short f[]={0,0,16,16,0,48,48,16,16,16,16,16,16,0,0,0};return f[r];}
    case 'j':{unsigned short f[]={0,0,8,8,0,8,8,8,8,8,8,8,8,216,112,0};return f[r];}
    case 'k':{unsigned short f[]={0,0,128,128,128,134,140,184,240,248,140,134,130,0,0,0};return f[r];}
    case 'l':{unsigned short f[]={0,0,48,48,16,16,16,16,16,16,16,16,16,0,0,0};return f[r];}
    case 'm':{unsigned short f[]={0,0,0,0,0,252,254,146,146,146,146,146,146,0,0,0};return f[r];}
    case 'n':{unsigned short f[]={0,0,0,0,0,252,238,198,130,130,130,130,130,0,0,0};return f[r];}
    case 'o':{unsigned short f[]={0,0,0,0,0,124,108,198,130,130,198,108,124,0,0,0};return f[r];}
    case 'p':{unsigned short f[]={0,0,0,0,0,252,236,198,130,130,198,236,252,128,128,0};return f[r];}
    case 'q':{unsigned short f[]={0,0,0,0,0,126,110,198,130,130,198,110,126,2,2,0};return f[r];}
    case 'r':{unsigned short f[]={0,0,0,0,0,252,228,128,128,128,128,128,128,0,0,0};return f[r];}
    case 's':{unsigned short f[]={0,0,0,0,0,124,198,192,248,60,6,198,124,0,0,0};return f[r];}
    case 't':{unsigned short f[]={0,0,0,32,32,252,32,32,32,32,32,48,28,0,0,0};return f[r];}
    case 'u':{unsigned short f[]={0,0,0,0,0,130,130,130,130,130,198,238,126,0,0,0};return f[r];}
    case 'v':{unsigned short f[]={0,0,0,0,0,130,198,68,108,108,56,56,16,0,0,0};return f[r];}
    case 'w':{unsigned short f[]={0,0,0,0,0,130,130,214,214,124,124,108,108,0,0,0};return f[r];}
    case 'x':{unsigned short f[]={0,0,0,0,0,130,198,108,56,56,108,198,130,0,0,0};return f[r];}
    case 'y':{unsigned short f[]={0,0,0,0,0,130,198,68,108,44,56,24,48,48,32,0};return f[r];}
    case 'z':{unsigned short f[]={0,0,0,0,0,254,6,12,24,48,96,192,254,0,0,0};return f[r];}
    case '{':{unsigned short f[]={0,4,28,24,16,16,16,48,96,48,16,16,16,24,12,0};return f[r];}
    case '|':{unsigned short f[]={0,16,16,16,16,16,16,16,16,16,16,16,16,16,16,0};return f[r];}
    case '}':{unsigned short f[]={0,64,112,48,16,16,16,24,12,24,16,16,16,48,96,0};return f[r];}
    case '~':{unsigned short f[]={0,0,0,0,0,0,0,240,254,30,0,0,0,0,0,0};return f[r];}
    case ' ':return 0;
    default:{unsigned short f[]={0,0,124,238,198,134,6,12,24,16,0,16,16,0,0,0};return f[r];}}}
#endif
