#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int argc,char **argv,char **env)
{
    (void)env;
    return argc==2&&!strcmp(argv[1],"child")&&getenv("TEST")&&!strcmp(getenv("TEST"),"exec")&&getpid()>1?42:99;
}
