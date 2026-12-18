#pragma once

#include <stddef.h>
#include <stdint.h>
#include "model.h"

typedef int (*SonFormatParser)(const uint8_t* data, size_t size, SonSong* song, char** error);

int parse_gp1(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_gp2(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_gp3(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_gp4(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_gp5(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_gpx(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_midi(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_tg_zip(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_tg_legacy(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_ptb(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_tef2(const uint8_t* data, size_t size, SonSong* song, char** error);
int parse_tef3(const uint8_t* data, size_t size, SonSong* song, char** error);

void son_set_error(char** error, const char* fmt, ...);
char* son_read_all_file(const char* path, size_t* out_size, char** error);
int son_write_all_file(const char* path, const char* data, size_t size, char** error);
