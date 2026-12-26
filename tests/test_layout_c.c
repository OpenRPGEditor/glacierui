#include "WORKSPACE_C.h"
#include <string.h>

int main(void) {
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
      return strcmp(node->type, "LineEdit") || strcmp(node->text, "Winter garden");
    }
  }

  return 4;
}
