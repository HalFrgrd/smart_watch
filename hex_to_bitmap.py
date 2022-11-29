import numpy as np

# hex_nums = np.array([0x15, 0x3a, 0x20], dtype=np.uint8).reshape((-1,1))
# print(hex_nums)
# x = np.unpackbits(hex_nums, axis=1).T

# print(np.array2string(x, formatter={'int':lambda x: "X" if x else " "}, separator=""))

# for num in hex_nums:
#     bits = bin(num)[2:].zfill(8)
#     # print(len(bits), bits, num)
#     # print("|", end="")
#     bitmap = bits.replace("1", "X").replace("0", " ")
#     # for bit in bits:
#     #     if bit == '1':
#     #         print("X", end="")
#     #     else:
#     #         print(" ", end="")
#     print(f"|{bitmap}|")
#     # print("|")
    # print()


hex_nums = [0x8e, 0xd4, 0x84, 0x3a, 0x51]
print(", ".join(format(x, '#010b') for x in hex_nums))

bin_nums = [0b10001110, 0b11011100, 0b01000010, 0b00111011, 0b01110001]
print(", ".join([hex(x) for x in bin_nums]))

# print(bin())

binary_stream = "".join(format(x, '08b') for x in bin_nums)
# print(binary_stream)
width = 5
height = 8
for num_lines,i in enumerate(range(0, len(binary_stream), width)):
    if num_lines >= height:
        break
    print(binary_stream[i:i+width].replace("1", "■").replace("0", "▢"))
    