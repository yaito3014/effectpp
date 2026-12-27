find_package(Catch2 REQUIRED CONFIG)

function(yk_effectpp_add_test test_name)
  set(_exec_name yk_effectpp_${test_name}_test)
  add_executable(${_exec_name} ${test_name}.cpp)
  target_link_libraries(${_exec_name} PRIVATE yk_effectpp::yk_effectpp Catch2::Catch2WithMain)
endfunction()

yk_effectpp_add_test(type_list)
yk_effectpp_add_test(eff)
yk_effectpp_add_test(handle)
yk_effectpp_add_test(state)
yk_effectpp_add_test(resumption)
yk_effectpp_add_test(requirements)
