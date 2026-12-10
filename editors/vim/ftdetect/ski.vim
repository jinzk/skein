" Ski filetype detection.
augroup ski_filetype
  autocmd!
  autocmd BufRead,BufNewFile *.ski setfiletype ski
  autocmd BufRead,BufNewFile *.skein setfiletype ski
augroup END
