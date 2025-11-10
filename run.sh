make clean
make dirs
make elf
make asm
cp tools/createimage build/
cd build
./createimage --extended bootblock main print1 print2 fly lock1 lock2 sleep timer
cd ..
