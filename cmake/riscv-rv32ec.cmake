set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv32)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_C_COMPILER riscv-none-elf-gcc)
set(CMAKE_ASM_COMPILER riscv-none-elf-gcc)
set(CMAKE_OBJCOPY riscv-none-elf-objcopy)
set(CMAKE_OBJDUMP riscv-none-elf-objdump)
set(CMAKE_SIZE riscv-none-elf-size)

set(ARCH_FLAGS "-march=rv32ec_zicsr -mabi=ilp32e")
set(CMAKE_C_FLAGS_INIT "${ARCH_FLAGS} -ffreestanding -fno-builtin -Wall -Wextra -Werror")
set(CMAKE_ASM_FLAGS_INIT "${ARCH_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${ARCH_FLAGS} -nostdlib -Wl,--gc-sections")
