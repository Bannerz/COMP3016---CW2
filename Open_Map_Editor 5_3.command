#!/bin/zsh
editor="${0:A:h}/Plymouth_Editor"
open -n -a "/Applications/Blender.app" --args \
  "$editor/Map_Layout.blend" --python "$editor/scripts/editor_ui.py"
