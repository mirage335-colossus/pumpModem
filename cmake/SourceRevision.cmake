# Keep the build report and the runtime diagnostic revision on one validated
# source of Git provenance. The short revision is public clipboard metadata.
function(datapump_source_revision source_root git_executable
         out_revision out_commit out_warning)
  set(_revision "source archive (Git unavailable)")
  set(_source_commit "unavailable")
  set(_warning "")
  if(git_executable AND EXISTS "${source_root}/.git")
    set(_git_query "${git_executable}" -c "safe.directory=${source_root}")
    execute_process(COMMAND ${_git_query} rev-parse HEAD
      WORKING_DIRECTORY "${source_root}"
      OUTPUT_VARIABLE _git_commit OUTPUT_STRIP_TRAILING_WHITESPACE
      RESULT_VARIABLE _git_result ERROR_VARIABLE _git_error)
    string(LENGTH "${_git_commit}" _git_commit_length)
    if(_git_result EQUAL 0 AND _git_commit MATCHES "^[0-9a-f]+$" AND
        (_git_commit_length EQUAL 40 OR _git_commit_length EQUAL 64))
      set(_source_commit "${_git_commit}")
      set(_revision "${_source_commit}")
      execute_process(COMMAND ${_git_query} rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${source_root}"
        OUTPUT_VARIABLE _git_revision OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _git_result ERROR_VARIABLE _git_error)
      if(_git_result EQUAL 0 AND _git_revision MATCHES "^[0-9a-f]+$")
        set(_revision "${_git_revision}")
      else()
        string(SUBSTRING "${_git_error}" 0 512 _git_error)
        set(_warning "Git short revision unavailable: ${_git_error}")
      endif()
      execute_process(COMMAND ${_git_query} status --porcelain --untracked-files=normal
        WORKING_DIRECTORY "${source_root}"
        OUTPUT_VARIABLE _changes
        RESULT_VARIABLE _git_result ERROR_VARIABLE _git_error)
      if(_git_result EQUAL 0)
        if(_changes)
          string(APPEND _revision " (working tree modified)")
        endif()
      else()
        string(APPEND _revision " (working tree status unavailable)")
        string(SUBSTRING "${_git_error}" 0 512 _git_error)
        set(_warning "Git working tree status unavailable: ${_git_error}")
      endif()
    else()
      set(_revision "Git lookup failed")
      string(SUBSTRING "${_git_error}" 0 512 _git_error)
      set(_warning "Git source commit unavailable: ${_git_error}")
    endif()
  endif()
  set(${out_revision} "${_revision}" PARENT_SCOPE)
  set(${out_commit} "${_source_commit}" PARENT_SCOPE)
  set(${out_warning} "${_warning}" PARENT_SCOPE)
endfunction()
