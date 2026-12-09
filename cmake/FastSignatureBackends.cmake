# Fast-only portable source builds. The two SQIsign parameter sets have
# different integer workspace sizes and must compile with separate namespaces.
set(_fast_backend_dir "${CMAKE_CURRENT_LIST_DIR}/../src/fast")
set(_fast_sqi_dir "${CMAKE_CURRENT_LIST_DIR}/../third_party/sqisign")
set(_fast_pq_dir "${CMAKE_CURRENT_LIST_DIR}/../third_party/fast-signatures")

file(GLOB _fast_sqi_common LIST_DIRECTORIES FALSE
  "${_fast_sqi_dir}/src/ec/ref/lvlx/*.c"
  "${_fast_sqi_dir}/src/gf/ref/lvlx/*.c"
  "${_fast_sqi_dir}/src/hd/ref/lvlx/*.c"
  "${_fast_sqi_dir}/src/id2iso/ref/lvlx/*.c"
  "${_fast_sqi_dir}/src/mp/ref/lvlx/*.c"
  "${_fast_sqi_dir}/src/quaternion/ref/lvlx/*.c"
  "${_fast_sqi_dir}/src/quaternion/ref/lvlx/lll/*.c"
  "${_fast_sqi_dir}/src/verification/ref/lvlx/*.c")
function(datapump_fast_sqisign level variant)
  set(target datapump_fast_sqisign_${level})
  set(precomputed "${_fast_sqi_dir}/src/precomp/ref/${variant}")
  file(GLOB precompiled LIST_DIRECTORIES FALSE "${precomputed}/*.c")
  add_library(${target} OBJECT
    "${_fast_backend_dir}/signature_backend_sqisign.c"
    "${_fast_sqi_dir}/src/sqisign.c"
    "${_fast_sqi_dir}/src/common/generic/mem.c"
    "${_fast_sqi_dir}/src/common/generic/prng.c"
    "${_fast_sqi_dir}/src/gf/ref/${variant}/fp_${variant}.c"
    "${_fast_sqi_dir}/src/signature/ref/lvlx/encode_secret.c"
    "${_fast_sqi_dir}/src/signature/ref/lvlx/keygen.c"
    "${_fast_sqi_dir}/src/signature/ref/lvlx/sign.c"
    ${_fast_sqi_common} ${precompiled})
  target_compile_features(${target} PRIVATE c_std_11)
  target_link_libraries(${target} PRIVATE OpenSSL::Crypto)
  target_compile_definitions(${target} PRIVATE
    DATAPUMP_SQISIGN_BACKEND=datapump_fast_sqisign_${level}
    SQISIGN_BUILD_TYPE_REF SQISIGN_VARIANT=${variant} SQISIGN_GF_IMPL_REF ENABLE_SIGN
    SQISIGN_NAMESPACE_GENERIC_AS_VARIANT=1 randombytes=datapump_fast_sqisign_random)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -fno-strict-aliasing)
  endif()
  target_include_directories(${target} PRIVATE
    "${_fast_sqi_dir}/include" "${_fast_sqi_dir}/src/common/generic/include"
    "${_fast_sqi_dir}/src/hd/ref/lvlx"
    "${_fast_sqi_dir}/src/quaternion/ref/lvlx/internal_quaternion_headers"
    "${_fast_sqi_dir}/src/quaternion/ref/lvlx/lll" "${precomputed}/include")
  foreach(component IN ITEMS ec gf hd id2iso mp quaternion signature verification)
    target_include_directories(${target} PRIVATE "${_fast_sqi_dir}/src/${component}/ref/include")
  endforeach()
endfunction()

datapump_fast_sqisign(i p324_3)
datapump_fast_sqisign(v p664_17)
set(_fast_falcon_dir "${_fast_pq_dir}/falcon1024")
set(_fast_mldsa_dir "${_fast_pq_dir}/ml-dsa/mldsa")
add_library(datapump_fast_mldsa44 OBJECT "${_fast_mldsa_dir}/mldsa_native.c")
target_compile_features(datapump_fast_mldsa44 PRIVATE c_std_11)
target_compile_definitions(datapump_fast_mldsa44 PRIVATE
  MLD_CONFIG_PARAMETER_SET=44 randombytes=datapump_fast_signature_random)
target_include_directories(datapump_fast_mldsa44 PRIVATE "${_fast_mldsa_dir}")

file(GLOB _fast_falcon_sources LIST_DIRECTORIES FALSE "${_fast_falcon_dir}/*.c")
add_library(datapump_fast_signatures STATIC
  "${_fast_backend_dir}/signature_backend.c"
  "${_fast_sqi_dir}/src/common/generic/fips202.c"
  ${_fast_falcon_sources}
  $<TARGET_OBJECTS:datapump_fast_sqisign_i>
  $<TARGET_OBJECTS:datapump_fast_sqisign_v>
  $<TARGET_OBJECTS:datapump_fast_mldsa44>)
target_compile_features(datapump_fast_signatures PRIVATE c_std_11)
target_include_directories(datapump_fast_signatures PRIVATE
  "${_fast_falcon_dir}" "${_fast_mldsa_dir}" "${_fast_sqi_dir}/src/common/generic/include")
target_link_libraries(datapump_fast_signatures PRIVATE OpenSSL::Crypto)
