/* MDTEST.C -- core/mdrtf.c on its own: mdtest IN OUT makes OUT from IN, says what md_file_to_rtf said */
#include <stdio.h>
#include "mdrtf.h"

int main(int argc, char **argv)
{
    char msg[120];
    int ok;
    if (argc < 2) { puts("mdtest IN [OUT]"); return 2; }
    ok = md_file_to_rtf(argv[1], argc > 2 ? argv[2] : 0, msg);
    puts(msg);
    return ok ? 0 : 1;
}
