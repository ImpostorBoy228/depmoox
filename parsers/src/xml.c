#include "xml.h"
#include "model.h"
#include "parsers.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct ArenaBlock {
    struct ArenaBlock* next;
    size_t used;
    size_t cap;
    unsigned char data[];
} ArenaBlock;

typedef struct Arena {
    ArenaBlock* head;
} Arena;

#define ARENA_BLOCK_SIZE (64u * 1024u)

static void* arena_alloc(Arena* a, size_t size) {
    size = (size + 7u) & ~(size_t)7u;
    if (size == 0) {
        size = 8;
    }
    ArenaBlock* b = a->head;
    if (!b || b->used + size > b->cap) {
        size_t cap = size > ARENA_BLOCK_SIZE ? size : ARENA_BLOCK_SIZE;
        b = malloc(sizeof(ArenaBlock) + cap);
        if (!b) {
            return NULL;
        }
        b->next = a->head;
        b->used = 0;
        b->cap = cap;
        a->head = b;
    }
    void* p = b->data + b->used;
    b->used += size;
    memset(p, 0, size);
    return p;
}

static char* arena_strdup(Arena* a, const char* s) {
    size_t n = strlen(s) + 1;
    char* p = arena_alloc(a, n);
    if (p) memcpy(p, s, n);
    return p;
}

static char* arena_strndup(Arena* a, const char* s, size_t n) {
    char* p = arena_alloc(a, n + 1);
    if (p) {
        memcpy(p, s, n);
        p[n] = '\0';
    }
    return p;
}

void xml_free(XmlDoc* doc) {
    if (!doc) {
        return;
    }
    Arena* a = doc->arena;
    if (a) {
        ArenaBlock* b = a->head;
        while (b) {
            ArenaBlock* next = b->next;
            free(b);
            b = next;
        }
        free(a);
    }
    doc->arena = NULL;
    doc->root = NULL;
}

static int hex_val(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t decode_entity(const uint8_t* s, size_t len, size_t* consumed, char* out) {
    if (len < 3 || s[0] != '&') {
        return 0;
    }
    size_t semi = 1;
    while (semi < len && semi < 12 && s[semi] != ';') {
        semi++;
    }
    if (semi >= len || s[semi] != ';') {
        return 0;
    }
    size_t body = semi - 1;
    const char* p = (const char*)s + 1;
    *consumed = semi + 1;
    if (body == 2 && memcmp(p, "lt", 2) == 0) { out[0] = '<'; return 1; }
    if (body == 2 && memcmp(p, "gt", 2) == 0) { out[0] = '>'; return 1; }
    if (body == 3 && memcmp(p, "amp", 3) == 0) { out[0] = '&'; return 1; }
    if (body == 4 && memcmp(p, "quot", 4) == 0) { out[0] = '"'; return 1; }
    if (body == 4 && memcmp(p, "apos", 4) == 0) { out[0] = '\''; return 1; }
    if (body >= 1 && p[0] == '#') {
        uint32_t cp = 0;
        size_t i = 1;
        int base = 10;
        if (i < body && (p[i] == 'x' || p[i] == 'X')) {
            base = 16;
            i++;
        }
        if (i >= body) {
            return 0;
        }
        for (; i < body; i++) {
            int v = hex_val((unsigned char)p[i]);
            if (v < 0 || v >= base) {
                return 0;
            }
            cp = cp * (uint32_t)base + (uint32_t)v;
            if (cp > 0x10FFFF) {
                return 0;
            }
        }
        if (cp < 0x80) {
            out[0] = (char)cp;
            return 1;
        } else if (cp < 0x800) {
            out[0] = (char)(0xC0 | (cp >> 6));
            out[1] = (char)(0x80 | (cp & 0x3F));
            return 2;
        } else if (cp < 0x10000) {
            out[0] = (char)(0xE0 | (cp >> 12));
            out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[2] = (char)(0x80 | (cp & 0x3F));
            return 3;
        } else {
            out[0] = (char)(0xF0 | (cp >> 18));
            out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[3] = (char)(0x80 | (cp & 0x3F));
            return 4;
        }
    }
    return 0;
}

static char* decode_text(Arena* a, const uint8_t* s, size_t len) {
    char* out = arena_alloc(a, len + 1);
    if (!out) {
        return NULL;
    }
    size_t o = 0;
    size_t i = 0;
    while (i < len) {
        if (s[i] == '&') {
            size_t consumed = 0;
            char tmp[4];
            size_t n = decode_entity(s + i, len - i, &consumed, tmp);
            if (n > 0) {
                memcpy(out + o, tmp, n);
                o += n;
                i += consumed;
                continue;
            }
        }
        out[o++] = (char)s[i++];
    }
    out[o] = '\0';
    return out;
}

static void append_text(Arena* a, XmlNode* node, const uint8_t* s, size_t len) {
    if (!node || len == 0) {
        return;
    }
    char* part = decode_text(a, s, len);
    if (!part) {
        return;
    }
    if (!node->text) {
        node->text = part;
        return;
    }
    size_t old_len = strlen(node->text);
    size_t add_len = strlen(part);
    char* joined = arena_alloc(a, old_len + add_len + 1);
    if (!joined) {
        return;
    }
    memcpy(joined, node->text, old_len);
    memcpy(joined + old_len, part, add_len + 1);
    node->text = joined;
}

static int is_name_char(int c) {
    return isalnum(c) || c == '_' || c == ':' || c == '-' || c == '.';
}

static void skip_ws(const uint8_t* data, size_t size, size_t* pos) {
    while (*pos < size && isspace((unsigned char)data[*pos])) {
        (*pos)++;
    }
}

static void skip_misc(const uint8_t* data, size_t size, size_t* pos) {
    while (*pos < size) {
        skip_ws(data, size, pos);
        if (*pos >= size || data[*pos] != '<') {
            return;
        }
        if (*pos + 3 < size && data[*pos + 1] == '!' && data[*pos + 2] == '-' && data[*pos + 3] == '-') {
            size_t p = *pos + 4;
            while (p + 2 < size && !(data[p] == '-' && data[p + 1] == '-' && data[p + 2] == '>')) {
                p++;
            }
            *pos = p + 2 < size ? p + 3 : size;
        } else if (*pos + 1 < size && data[*pos + 1] == '?') {
            size_t p = *pos + 2;
            while (p + 1 < size && !(data[p] == '?' && data[p + 1] == '>')) {
                p++;
            }
            *pos = p + 1 < size ? p + 2 : size;
        } else if (*pos + 8 < size && memcmp(data + *pos, "<!DOCTYPE", 9) == 0) {
            int bracket = 0;
            size_t p = *pos + 9;
            while (p < size) {
                if (data[p] == '[') bracket++;
                else if (data[p] == ']' && bracket > 0) bracket--;
                else if (data[p] == '>' && bracket == 0) {
                    p++;
                    break;
                }
                p++;
            }
            *pos = p;
        } else {
            return;
        }
    }
}

int xml_parse(const uint8_t* data, size_t size, XmlDoc* doc, char** error) {
    memset(doc, 0, sizeof(*doc));
    Arena* a = calloc(1, sizeof(Arena));
    if (!a) {
        son_set_error(error, "out of memory");
        return 0;
    }
    doc->arena = a;
    size_t pos = 0;
    if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) {
        pos = 3;
    }
    XmlNode** stack = NULL;
    XmlNode*** child_tails = NULL;
    size_t depth = 0;
    size_t stack_cap = 0;
    XmlNode* root = NULL;
    XmlNode** root_tail = &root;
    int ok = 0;

    while (pos < size) {
        if (data[pos] != '<') {
            size_t start = pos;
            while (pos < size && data[pos] != '<') {
                pos++;
            }
            if (depth > 0) {
                append_text(a, stack[depth - 1], data + start, pos - start);
            }
            continue;
        }
        if (pos + 1 >= size) {
            break;
        }
        if (data[pos + 1] == '!') {
            if (pos + 8 < size && memcmp(data + pos, "<![CDATA[", 9) == 0) {
                size_t start = pos + 9;
                size_t p = start;
                while (p + 2 < size && !(data[p] == ']' && data[p + 1] == ']' && data[p + 2] == '>')) {
                    p++;
                }
                if (depth > 0) {
                    append_text(a, stack[depth - 1], data + start, p - start);
                }
                pos = p + 2 < size ? p + 3 : size;
                continue;
            }
            size_t save = pos;
            skip_misc(data, size, &pos);
            if (pos == save) {
                while (pos < size && data[pos] != '>') pos++;
                if (pos < size) pos++;
            }
            continue;
        }
        if (data[pos + 1] == '?') {
            skip_misc(data, size, &pos);
            continue;
        }
        if (data[pos + 1] == '/') {
            pos += 2;
            size_t name_start = pos;
            while (pos < size && is_name_char((unsigned char)data[pos])) pos++;
            size_t name_len = pos - name_start;
            while (pos < size && data[pos] != '>') pos++;
            if (pos < size) pos++;
            if (depth > 0) {
                if (name_len == strlen(stack[depth - 1]->name) &&
                    memcmp(stack[depth - 1]->name, data + name_start, name_len) == 0) {
                    depth--;
                } else {
                    for (size_t d = depth; d > 0; d--) {
                        if (strlen(stack[d - 1]->name) == name_len &&
                            memcmp(stack[d - 1]->name, data + name_start, name_len) == 0) {
                            depth = d - 1;
                            break;
                        }
                    }
                }
            }
            continue;
        }
        pos++;
        size_t name_start = pos;
        while (pos < size && is_name_char((unsigned char)data[pos])) pos++;
        if (pos == name_start) {
            while (pos < size && data[pos] != '>') pos++;
            if (pos < size) pos++;
            continue;
        }
        XmlNode* node = arena_alloc(a, sizeof(XmlNode));
        if (!node) {
            son_set_error(error, "out of memory");
            goto done;
        }
        node->name = arena_strndup(a, (const char*)data + name_start, pos - name_start);
        if (!node->name) {
            son_set_error(error, "out of memory");
            goto done;
        }
        XmlAttr** attr_tail = &node->attrs;
        int self_closing = 0;
        while (pos < size) {
            skip_ws(data, size, &pos);
            if (pos >= size) break;
            if (data[pos] == '>') {
                pos++;
                break;
            }
            if (data[pos] == '/' && pos + 1 < size && data[pos + 1] == '>') {
                self_closing = 1;
                pos += 2;
                break;
            }
            size_t an_start = pos;
            while (pos < size && is_name_char((unsigned char)data[pos])) pos++;
            if (pos == an_start) {
                pos++;
                continue;
            }
            XmlAttr* attr = arena_alloc(a, sizeof(XmlAttr));
            if (!attr) {
                son_set_error(error, "out of memory");
                goto done;
            }
            attr->name = arena_strndup(a, (const char*)data + an_start, pos - an_start);
            skip_ws(data, size, &pos);
            if (pos < size && data[pos] == '=') {
                pos++;
                skip_ws(data, size, &pos);
                if (pos < size && (data[pos] == '"' || data[pos] == '\'')) {
                    char quote = (char)data[pos++];
                    size_t val_start = pos;
                    while (pos < size && data[pos] != (uint8_t)quote) pos++;
                    attr->value = decode_text(a, data + val_start, pos - val_start);
                    if (pos < size) pos++;
                } else {
                    size_t val_start = pos;
                    while (pos < size && !isspace((unsigned char)data[pos]) && data[pos] != '>' && data[pos] != '/') pos++;
                    attr->value = decode_text(a, data + val_start, pos - val_start);
                }
            } else {
                attr->value = arena_strdup(a, "");
            }
            *attr_tail = attr;
            attr_tail = &attr->next;
        }
        if (depth == 0) {
            *root_tail = node;
            root_tail = &node->next;
        } else {
            *child_tails[depth - 1] = node;
            child_tails[depth - 1] = &node->next;
        }
        if (self_closing) {
            continue;
        }
        if (depth == stack_cap) {
            size_t cap = stack_cap ? stack_cap * 2 : 16;
            XmlNode** grown = realloc(stack, cap * sizeof(XmlNode*));
            if (!grown) {
                son_set_error(error, "out of memory");
                goto done;
            }
            stack = grown;
            XmlNode*** grown_tails = realloc(child_tails, cap * sizeof(XmlNode**));
            if (!grown_tails) {
                son_set_error(error, "out of memory");
                goto done;
            }
            child_tails = grown_tails;
            stack_cap = cap;
        }
        stack[depth] = node;
        child_tails[depth] = &node->children;
        depth++;
    }
    ok = root != NULL;
    if (!ok) {
        son_set_error(error, "empty or invalid XML document");
    }
    doc->root = root;
done:
    free(stack);
    free(child_tails);
    if (!ok) {
        xml_free(doc);
    }
    return ok;
}

XmlNode* xml_child(const XmlNode* node, const char* name) {
    if (!node) return NULL;
    for (XmlNode* c = node->children; c; c = c->next) {
        if (strcmp(c->name, name) == 0) return c;
    }
    return NULL;
}

const char* xml_attr(const XmlNode* node, const char* name) {
    if (!node) return NULL;
    for (XmlAttr* a = node->attrs; a; a = a->next) {
        if (strcmp(a->name, name) == 0) return a->value;
    }
    return NULL;
}

int xml_attr_int(const XmlNode* node, const char* name, int fallback) {
    const char* v = xml_attr(node, name);
    if (!v || !*v) return fallback;
    char* end = NULL;
    long n = strtol(v, &end, 10);
    if (!end || *end) return fallback;
    return (int)n;
}

const char* xml_child_text(const XmlNode* node, const char* name) {
    XmlNode* c = xml_child(node, name);
    return c ? c->text : NULL;
}
