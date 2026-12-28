#include "FILE_TEXT_C.h"
#include "WORKSPACE_C.h"
#include <string.h>

int main(void) {
  if (FILE_TEXT_C.nodeCount != 1 || FILE_TEXT_C.nodes[0].text == NULL || strcmp(FILE_TEXT_C.nodes[0].text, "FileText.txt") != 0) {
    return 5;
  }

  const GlacierLayoutNode *caption = &FILE_TEXT_C.nodes[0];
  bool linked = false;
  for (size_t index = 0; index < caption->attributeCount; ++index) {
    const GlacierLayoutAttribute *field = &caption->attributes[index];
    if (strcmp(field->key, "textFromFile") == 0) {
      if (field->kind != GLACIER_BOOLEAN) {
        return 6;
      }

      linked = field->value.boolean;
    }
  }

  if (!linked) {
    return 6;
  }

  if (WORKSPACE_C.nodeCount < 8 || WORKSPACE_C.nodes[0].parent != -1 || WORKSPACE_C.connectionCount != 2) {
    return 1;
  }

  if (strcmp(WORKSPACE_C.connections[0].sender, "name") != 0 || strcmp(WORKSPACE_C.connections[0].receiver, "heading") != 0) {
    return 2;
  }

  for (size_t index = 1; index < WORKSPACE_C.nodeCount; ++index) {
    const GlacierLayoutNode *node = &WORKSPACE_C.nodes[index];
    if (node->parent < 0 || (size_t)node->parent >= index) {
      return 3;
    }

    if (node->id && !strcmp(node->id, "name")) {
      return strcmp(node->type, "LineEdit") != 0 || strcmp(node->text, "Winter garden") != 0;
    }
  }

  return 4;
}
