" Ski helpers: run a file and open a REPL.
"
" Set g:ski_executable to use a binary other than `ski`:
"   let g:ski_executable = './build/ski'

function! ski#executable() abort
  return get(g:, 'ski_executable', 'ski')
endfunction

function! ski#run(args) abort
  let l:target = empty(a:args) ? expand('%:p') : a:args
  if empty(l:target)
    echohl ErrorMsg
    echomsg 'Ski: no file to run'
    echohl None
    return
  endif

  if &modified && !empty(expand('%'))
    write
  endif

  execute '!' . shellescape(ski#executable()) . ' ' . shellescape(l:target)
endfunction

function! ski#repl() abort
  let l:cmd = shellescape(ski#executable()) . ' -i'
  if has('terminal')
    execute 'terminal' l:cmd
  else
    execute '!' . l:cmd
  endif
endfunction
