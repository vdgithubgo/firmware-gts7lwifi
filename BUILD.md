# gts7lwifi UEFI 骨架 — 构建说明

Tab S7 (SM-T870) 的 edk2-msm 板级骨架，fork 自 r8q 平台。
本目录只放我们新增/修改的板级文件（路径与上游仓内一致），不整仓复制。
上游：edk2-porting/edk2-msm @ e1952621f419f8db60ed28271264e1b5184c571d (2026-03-07)。

## 文件

- `Platform/Samsung/sm8250/gts7lwifi.dsc` — RAM_SIZE=8，FB PCD 2560x1600@0x9C000000，
  SimpleInit DPI 274，SMBIOS Samsung / Tab S7 / gts7lwifi
- `Platform/Samsung/sm8250/gts7lwifi.fdf.inc` — fs 驱动 + r8q 同款 ACPI 表；
  ButtonsDxe BSP 二进制已删，由自写 Gts7lButtonsDxe 替代（见下）
- `Platform/Samsung/sm8250/Drivers/Gts7lButtonsDxe/` — 物理按键驱动（2026-12-23）：
  VOL+ = PM8150L GPIO3（active-low）、VOL-/电源 = PM8150 PON RESIN/KPDPWR，
  SPMI PMIC arbiter 轮询（只读 + 入口一次性 GPIO3 输入配置）产
  SimpleTextIn/Ex（SCAN_UP/SCAN_DOWN/CR）进 UniXNU 菜单；硬件证据与
  消费者合同（PlatformBm handles[1]、Depex 保序）全在 .c 头注释
- `Platform/Samsung/sm8250/Library/gts7lwifi/PlatformMemoryMapLib/` — 内存图，
  按真机 live FDT reserved-memory reg + /proc/iomem 逐项排（2026-12-22 提取，
  bootloader T870ZCU2DWB2）。要点：DRAM 三段顶 0x280000000；PIL 簇 reg 连续
  0x89200000–0x9031c000；Display Reserved 0x9c000000+0x2400000（cont_splash
  0x2300000 + dfps）；uh_heap 0xb0400000 保留（r8q 那里是 conventional）；
  sec_debug_rdx 0x100000000 切分 RAM Partition；HLOS 9 截到段1顶 0xbbb00000
- `configs/devices/gts7lwifi.conf` — mkbootimg 参数（os 13.0.0/2023-02/header v1，
  占位值，ABL 接受度待真机 fastboot boot 验）
- `tools/check-memory-map.py` — 静态核对：描述符重叠/越界/Conv 踩 FDT 保留区为硬失败
- `UniXNUCompatPkg/` — edk2-msm 的 edk2 版本太旧（无 MdePkg BaseFdtLib/FdtLib.h、
  无 AsmMacroLib.h、gLinuxEfiInitrdMediaGuid 未定义），UniXNU 模块编不过；
  本包补 FdtLib wrapper（ over EmbeddedPkg libfdt）+ AsmMacroLib.h + GUID
- `Silicon/Qualcomm/QcomPkg/PrePi/Pi.c` — 上游文件 + UniXNU entry-arg HOB
  （DAEE82E6…，x0 DTB 指针），UniXNURamDiskDxe 靠它找 initrd；其余未改
- `patches/unixnupkg-packages.patch.txt` — UniXNUPkg/DarwinBootPkg 拷入仓根后
  三+一个 INF 的 [Packages] 补行（库 INF 的 Packages 不能 DSC 覆盖，故拷贝不 symlink）

不在本目录：`Platform/Samsung/sm8250/FdtBlob_compat/gts7lwifi.dtb` 是真机提取的
live FDT（760564B，md5 a2365de8327cc32b2acb862536cb780b，extracted from the device），构建 bootimg 时尾随拼接，
需要时从提取物拷入，不随骨架分发。

## 构建（2026-12-23 实测）

```bash
sudo apt-get install -y gcc-aarch64-linux-gnu g++-aarch64-linux-gnu \
  gettext iasl nasm uuid-dev device-tree-compiler
git clone --depth 1 https://github.com/edk2-porting/edk2-msm.git
# 拷入本目录全部文件 + FdtBlob_compat/gts7lwifi.dtb（见上）
cd edk2-msm
taskset -c 0-2 ./build.sh --device gts7lwifi   # 子模块 depth1 自动拉，CLANG38
```

- 耗时 2m31s（含子模块克隆 + BaseTools 首编，3 核）；一次编通，无板级报错，
  只有上游既有 warning（Trim.py SyntaxWarning、QcomCommonDsc.inc 可疑表达式）
- FD：`workspace/Build/gts7lwifi/RELEASE_CLANG38/FV/SM8250_UEFI.fd`
  7340032 字节（= FD_SIZE 0x700000，FD_BASE 0xCE000000，configs/sm8250.conf），
  md5 f91cbaf5584490f8542434fe88a11daf
- bootimg：`boot-gts7lwifi.img` 6805504 字节，md5 d0d7b717980da69356dc1451279e016c，
  形态 gzip(BootShim+FD) 尾随 DTB、header v1、空 ramdisk（Silicon/platform.sh.inc）

## 内存图核对

```bash
python3 tools/check-memory-map.py   # 读 s7-extract 的 s7-fdt.dtb + iomem.txt
```

2026-12-23 结果 PASS：59 描述符（36 AddMem），无重叠、不越 DRAM 三段、
Conv/BsData 不踩 31 个 FDT 保留区、DRAM 全覆盖无 gap；FB 2560x1600x4=0xfa0000
装得进 cont_splash 0x2300000（stride/方向未验）。
Advisory（非硬失败）：Conv 与 iomem reserved 重叠若干——0xa2a70000 一带、
0xe3c00000–0xffc00000、0x1ec000000–0x200000000、0x276c00000 起至顶——
判为 kernel 运行时 carveout（CMA/安全区），UEFI 阶段不存在；但顶段
0x276c00000+ 是否有 TZ 固定 carveout 须真机首启时留意。

## UniXNU 嫁接（2026-12-23 第五阶段，主机侧编通）

DSC [Components] + fdf.inc 加四模块：UniXNU（118784B）/ UniXNUDxe（20480B）/
UniXNURamDiskDxe（24576B）/ DarwinBoot（65536B）。DiskIoDxe/PartitionDxe/
EnhancedFatDxe/EnglishDxe 上游 QcomCommonDsc.inc + sm8250.fdf 本就有，不重复加；
Decompress 协议由 DxeCore 产。HobLib 已映射 DxeHobLib；FdtLib 被 Qcom 映射到
EmbeddedPkg 原始 libfdt（无头文件），UniXNU 消费者在 DSC 里覆盖为
UniXNUCompatPkg FdtLibCompat + NULL libfdt 对象；UniXNULib 新增映射。

构建前置：拷入本目录全部文件，
UniXNUPkg（源 UniXNU/package/UniXNUPkg）与 DarwinBootPkg（源
UniXNU/drivers/DarwinBoot/DarwinBootPkg）拷入仓根并按
patches/unixnupkg-packages.patch.txt 补 [Packages] 行。

结果（taskset -c 0-2，45s，rc=0）：FD 7340032B（FD_SIZE 0x700000@0xCE000000）
md5 bab96a84a1dc60a6d65a726a058009e8；boot-gts7lwifi.img 6862848B
md5 11f03396f2019d775ae12ca89597aab3（header v1，kernel 6858656B=
gzip(BootShim+FD)+DTB，ramdisk 1B 空占位）。FV 共 94 个 FFS 文件，六件必需
模块（UniXNU/UniXNUDxe/UniXNURamDiskDxe/DarwinBoot/DiskIoDxe/Fat）+ PartitionDxe/
EnglishDxe 均在，GUID 与 INF FILE_GUID 逐一对上。
check-memory-map.py 复跑 PASS（advisory 同前）。

board.toml 同批对齐（UniXNU-gts7lwifi/board.toml）：firmware dsc/fd 真路径、
FD base/size 注释、dram_size=0x200000000、owned_memory_size=0x175000000
（窗口预期 0x10AE7C000..0x27FE7C000，算法见 board 注释）、dram-holes/outside
显式空+理由；T970 九个私有 define 全丢弃并逐个写理由（UFS_INHERITED_HANDOFF
未复刻，语义未知，留真机阶段）。

## 真机首启还差什么

1. payload 落点：boot 分区只有 68MiB，512MiB payload 装不下（第四阶段结论），
   ramdisk 现在是 1B 空占位；落点方案（userdata 重分/ESP/瘦身分段）未定，
   定了才能组 payload FAT 卷进 ramdisk，UniXNURamDiskDxe 才有东西发布。
2. ABL 接受度：fastboot boot（不刷）验 header v1/os 占位值、gzip kernel、
   splash 保持与 FB 方向/stride、内存图踩区（尤其顶段 0x276c00000+ 与
   0x1ec000000–0x200000000 的 iomem reserved 是否 TZ 固定 carveout——
   owned 窗口覆盖这两段，踩了 kernel 会挂；首启若挂先缩 owned 到
   0x16BC00000 避顶段再试）。
3. UFS handoff：BSP UFSDxe 能否枚举、ShengUfs 是否需要 inherited 状态，
   真机验。按键驱动已补（Gts7lButtonsDxe，2026-12-23 编通：FD
   7340032B md5 54a3a53e96c0a2d68dca2c63d39e2f1d、bootimg 6864896B
   md5 3b1e852ef12a94f9d6628bbb8f65c240，FV 95 件含驱动 20480B）；
   真机核 arbiter 通道/GPIO3 极性/PON RT_STS 位，失效时 USB 键盘
   （XhciDxe+UsbKbDxe 已在 FD）与默认超时条目兜底。
4. gpu.addon + owner trust bundle、userdata SHNGROOT 组装、NT36523
   面板/触控/电池适配——均不在本阶段，见下。
