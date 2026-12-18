#include "../include/son_parsers.h"
#include "arrange.h"
#include "binreader.h"
#include "model.h"
#include "parsers.h"

#include <stdlib.h>
#include <string.h>

int parse_tef3(const uint8_t* data, size_t size, SonSong* song, char** error) {
    (void)data;
    (void)size;
    (void)song;
    son_set_error(error, "TablEdit v3 parser is not fully implemented yet");
    return 0;
}
