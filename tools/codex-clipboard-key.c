/* Standalone helper for the Codex Velocitty launcher.
 * Build with Fil-C 0.687 from the repository root:
 * /opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror tools/codex-clipboard-key.c -o codex-clipboard-key
 * Arguments: lowercase shortcut key and selection state (selected or empty).
 * The caller handles Ctrl and modifier filtering and executes the printed action.
 */
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;

    if (strcmp(argv[1], "v") == 0)
        puts("paste");
    else if (strcmp(argv[1], "c") == 0 && strcmp(argv[2], "selected") == 0)
        puts("copy");
    else
        puts("forward");
    return fflush(stdout) == 0 ? 0 : 1;
}
