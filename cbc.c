#define CBC_IMPLEMENTATION
#define CBC_STRIP_PREFIX
#include "cbc.h"

int main(int argc, char** argv)
{
    log_level_change(DEBUG);
    auto_rebuild(argc, argv);
    Cmd cmd = {0};
    cmd_append(&cmd, "clang");
    cc_inputs(&cmd, "src/main.c");
    cc_output(&cmd, "quadtree");
    cmd_run(&cmd);
    return 0;
}
