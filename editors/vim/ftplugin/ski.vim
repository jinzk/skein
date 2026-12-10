" Ski filetype settings.
if exists('b:did_ftplugin')
  finish
endif
let b:did_ftplugin = 1

setlocal commentstring=//\ %s
setlocal comments=://
setlocal suffixesadd=.ski,.skein

command! -buffer -bar -nargs=? -complete=file SkiRun call ski#run(<q-args>)
command! -buffer -bar SkiRepl call ski#repl()

let b:undo_ftplugin =
      \ 'setlocal commentstring< comments< suffixesadd<'
      \ . ' | silent! delcommand SkiRun'
      \ . ' | silent! delcommand SkiRepl'
