    .text
    .global main

# -------------------------
# 函数: is_prime
# 参数: x10 = n
# 返回: x10 = 1 if prime, 0 if not
# -------------------------
is_prime:
    addi x11, x10, 0       # x11 = n
    li   x12, 2
    blt  x11, x12, not_prime  # n < 2 -> 0
    beq  x11, x12, prime      # n == 2 -> 1

    # n > 2，检查偶数
    andi x13, x11, 1
    beqz x13, not_prime       # n % 2 == 0 -> not prime

    li   x14, 3               # i = 3

prime_loop:
    mul  x15, x14, x14        # x15 = i*i
    bgt  x15, x11, prime      # if i*i > n -> prime

    rem  x16, x11, x14        # x16 = n % i
    beqz x16, not_prime       # 如果余数==0 -> not prime

    addi x14, x14, 2          # i += 2
    j    prime_loop

prime:
    li   x10, 1
    ret

not_prime:
    li   x10, 0
    ret

# -------------------------
# main函数
# -------------------------
main:
    li   x5, 1            # i = 1
    li   x6, 200          # upper limit

main_loop:
    addi x10, x5, 0       # 参数 n = i
    call is_prime         # 调用函数
    # 返回值在 x10，可以在 gdb 中查看是否为质数
    addi x5, x5, 1
    ble  x5, x6, main_loop

    ret
    
