# Preferences

- A preference is declared once, with its type and default, in a `BGAME_PREF_SECTION`:
  the struct, its instance at the defaults, a copy of the defaults and the key table all
  come from that one list, and `bgame_pref(name).field` is the variable itself, so a
  field's address goes to dear imgui as is. A header declares and the unit that defines
  `BGAME_DEFINE_PREFS` before it defines, as for sounds; `BGAME_DEFINE_PREF_SECTION` in a
  `.c` is a section private to that unit. A section nested in one is a
  `BGAME_PREF_GROUP`, never a `BGAME_PREF_SECTION`, which is a real macro and would
  expand as a section of its own before the outer one sees it. A string is
  `BGAME_PREF_STR` with its size, a fixed buffer, so the file never owns memory of the
  module. The types are `bool`, `int`, `unsigned` and `float`; another is a compile
  error, and so is a misspelled item, with an error that names the pasted identifier.
  An item's kind is carried through the expansion as the item's own public name, never a
  short token, so a macro such as `VAR` in a unit that includes the header cannot break a
  section.
  Two sections of one name fail at link. A group's struct is tagged after its section
  and its name, so a section named the same way collides with it.
- The file is sparse: a value at its default is not written, and one set back to it is
  removed with any group it leaves empty, so a default changed in the code reaches every
  player who never set the value. Nothing is written while everything is at its
  default. What the declarations do not know, a section or a key of another build, is
  kept. A value from the file is checked for its type and refused with a warning naming
  it, never for a range: a value that indexes something is checked by its reader. A
  refused value leaves the variable at its default, so the next write drops it.
- The app opens the file after the user directory is mounted and closes it before the app
  is destroyed; the close and every reload flush. Between them a flush is the app's call,
  where a change is done (a settings screen or a debug window closing), never once a
  frame, by the user's decision. A flush compares every section with the document and
  writes only on a difference, so a plain assignment needs no call of its own. What
  changed since the last flush is lost to a crash. A failed write is logged once until
  one succeeds.
- A section is not carried across a hot reload by remodule: bgame's before-reload hook
  flushes and its after-reload hook loads the new module's sections, which start from
  their defaults. So adding, removing or retyping a value, or changing a default, reloads
  cleanly, where remodule's copy would reset a section whose size changed. A value the
  app applies elsewhere (a bus volume) is applied in its `init` on every run of it,
  after the reload's load.
- CF's JSON never copies a string: a key or a value set from a section points into the
  module, which a reload frees. The document is written to text and parsed back after
  every change, which the write needs anyway, so it owns every string it holds. Nothing
  may add to the document without going through that.
- The file is rewritten whole, without a rename: a crash during the write leaves a file
  that does not parse, which is logged and read as all defaults, and the next change
  overwrites it. CF's parser accepts comments and its writer drops them, so a comment
  written by hand is lost on the first write. On the web a write asks the page for the
  user directory's sync, as the game's save does.
- Not covered: a setting read before `bgame_app_make` (the window's size or mode), since
  `cf_make_app` asserts when PhysFS is already up; the open would have to bring PhysFS up
  and down around its read.
