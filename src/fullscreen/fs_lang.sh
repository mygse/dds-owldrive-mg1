# Sourced by build.sh and the render_*_host.sh scripts: the language of the drawing program, from the environment variable
# OWL_LANG (0 / en = English and the default, 1 / tr = Turkish, 2 / ru = Russian). Sets
#   FS_LANG  en | tr | ru        FS_DEF  compiler flag (empty for English)
#   FS_FONT  font data file      FS_SUF  name suffix (empty, _tr, _ru)
case "${OWL_LANG:-0}" in
  0|en) FS_LANG=en; FS_DEF="";            FS_FONT=fs_font_data.c;    FS_SUF="";;
  1|tr) FS_LANG=tr; FS_DEF="-DOWL_LANG=1"; FS_FONT=fs_font_data_tr.c; FS_SUF=_tr;;
  2|ru) FS_LANG=ru; FS_DEF="-DOWL_LANG=2"; FS_FONT=fs_font_data_ru.c; FS_SUF=_ru;;
  *) echo "unknown OWL_LANG '$OWL_LANG' (use en, tr or ru)" >&2; exit 1;;
esac
