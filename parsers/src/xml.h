#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct XmlAttr {
    char* name;
    char* value;
    struct XmlAttr* next;
} XmlAttr;

typedef struct XmlNode {
    char* name;
    XmlAttr* attrs;
    struct XmlNode* children;
    struct XmlNode* next;
    char* text;
} XmlNode;

typedef struct XmlDoc {
    XmlNode* root;
    void* arena;
} XmlDoc;

int xml_parse(const uint8_t* data, size_t size, XmlDoc* doc, char** error);
void xml_free(XmlDoc* doc);
XmlNode* xml_child(const XmlNode* node, const char* name);
const char* xml_attr(const XmlNode* node, const char* name);
const char* xml_child_text(const XmlNode* node, const char* name);
int xml_attr_int(const XmlNode* node, const char* name, int fallback);
