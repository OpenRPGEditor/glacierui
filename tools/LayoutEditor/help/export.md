# Export layouts
Save the layout before exporting. Keep the generated header and implementation together so both describe the same controls.

## Generate a pair
From File, choose the C++ or C export. Choose the destination header. Designer writes a matching source file beside it. C++ uses `.hpp` and `.cpp`. C uses `.h` and `.c`.

## Update sources
Designer remembers the header path relative to the project. After editing the form, choose Update sources to refresh the pair. If you move the files, export again to select their new location.

Keep application behavior in your own code so regenerating the layout preserves your changes. [Review connections](connections)
