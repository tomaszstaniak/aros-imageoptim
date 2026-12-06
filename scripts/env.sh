# Source from bash or zsh: . scripts/env.sh
# Precedence: environment > local.env > nothing (machine paths have no defaults).
_io_root=$(cd "$(dirname "${BASH_SOURCE[0]:-${(%):-%x}}")/.." && pwd)
IO_ROOT=$_io_root
export IO_ROOT
if [ -f "$_io_root/local.env" ]; then
  while IFS= read -r _line || [ -n "$_line" ]; do
    case $_line in ''|'#'*) continue ;; esac
    _key=${_line%%=*}
    _val=${_line#*=}
    _val=${_val#\"}; _val=${_val%\"}
    eval "_cur=\${$_key-}"
    if [ -z "$_cur" ] && [ -n "$_val" ]; then
      case $_val in ./*|../*) _val="$_io_root/$_val" ;; esac
      export "$_key=$_val"
    fi
  done < "$_io_root/local.env"
fi
unset _io_root _line _key _val _cur
