Vitej v EnoaOS!
===============

Vyvojarsky operacni system od EnoaSoft, postaveny od nuly:
vlastni UEFI bootloader, vlastni kernel v C++20, vlastni ovladace.

Tento soubor cte kernel z disku pres AHCI -> GPT -> FAT32 -> VFS.

Zkus:
  ls /bin            programy na disku
  run hello          prvni program v ring 3
  bg bounce          animace na pozadi
  run mandel         Mandelbrotova mnozina (SSE)
  run fputest        3 procesy s FPU zaroven
  run cat /readme.txt
  ps, mem, disks, lspci, acpi
