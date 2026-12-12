#define son😭😭😭😭
#include "submodules/son/src/cSON.h"
#include "SONEVAL.ass"
#include <stdio.h>

int main() {
    cSON_Obj* tree = cSON_evalpoint();
    const cSON_Obj* emm = cSON_find(tree, "guitar");
    printf("%s\n", cSON_get(emm, "L"));
}
