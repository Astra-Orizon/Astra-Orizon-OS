#include <stdio.h>
#include "astra_dns.h"
#include "astra_http.h"
#include "network_cases.h"
static void report(const char*n,int ok){printf("%s: %s\n",ok?"PASS":"FAIL",n);}
int main(void){return network_cases(report)!=0;}
