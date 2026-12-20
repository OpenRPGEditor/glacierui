#include "WorkspaceC.h"
#include <string.h>

int main(void) {
  if (WorkspaceC.nodeCount < 8 || WorkspaceC.nodes[0].parent != -1 || WorkspaceC.connectionCount != 2)
    return 1;
  if (strcmp(WorkspaceC.connections[0].sender, "name") || strcmp(WorkspaceC.connections[0].receiver, "heading"))
    return 2;
  for (size_t i = 1; i < WorkspaceC.nodeCount; ++i) {
    const GlacierLayoutNode *node = &WorkspaceC.nodes[i];
    if (node->parent < 0 || (size_t)node->parent >= i)
      return 3;
    if (node->id && !strcmp(node->id, "name"))
      return strcmp(node->type, "LineEdit") || strcmp(node->text, "Winter garden");
  }

  return 4;
}
