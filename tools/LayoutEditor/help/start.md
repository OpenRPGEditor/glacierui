# Getting started
Build a small form in Design, connect its controls, then try it in Preview. You can switch modes without saving the file first.

## Place widgets
- Choose Design in the toolbar. Drag a label and a line edit from the widget palette onto the canvas.
- Select the label. In Properties, change its `text` to Name. Use the arrow beside a property to restore its default.
- Give the line edit a unique `id` so you can refer to it from code.

## Connect and test
Use the buddy tool to drag from the label to the line edit to [create a buddy](connections#buddies). Switch to Preview and try the form with the keyboard.

## Save your work
Choose File > Save As to name your layout. Open the JSON panel to see how Designer stores it. You can also [generate source files](export) or [bundle images](resources) for your application.

## Keep text in a file
Save your layout, select a widget in Design, then choose Edit > Promote text to file. Pick a file beside the layout or in one of its subfolders. Save the layout again to keep the link.

Use Edit > Edit text file to change the linked text. Ctrl+S in this dialog writes the text file and updates the preview. Escape discards the draft. If someone else changed the file, Designer asks before replacing it.

To use an existing file, put its relative path in `text` and enable `textFromFile` in Properties. Packaged resources such as `:/assets/LICENSE` are read-only.
