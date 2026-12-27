# banks.mk: written by sp.py. Do not edit it by hand; run sp.py to change it.

# The bank rules use the file list code of the Makefile that sp.py new writes.
ifndef sp_lst_srcs
$(error banks.mk needs the Makefile of framework 0.2.0 or later. Run tools/sp_upgrade.py of the framework in this folder)
endif

SP_TYPE := nex
SP_LIB := lib/gitinit2gameshit
SP_BANK_NAMES := game gview ghud gset front
SP_BANK_game := 22
SP_BANK_gview := 23
SP_BANK_ghud := 19
SP_BANK_gset := 13
SP_BANK_front := 3
SP_PAGE_NAMES := boot disk
SP_PAGE_boot := 40
SP_PAGE_disk := 41

# Each page is linked at 0xC000, where sp_far8 runs it.
SP_PRAGMAS := -pragma-define:CRT_ORG_BANK_20_L=0xC000 -pragma-define:CRT_ORG_BANK_20_H=0xC000

# Output settings for the bank rules; the Makefile sets them (make V=1 prints full commands).
Q ?= @
SAY ?= @echo

# Data files placed by sp.py asset add: a change to one compiles its list again.
SP_ASSETS_main := 
SP_ASSETS_game := 
SP_ASSETS_gview := 
SP_ASSETS_ghud := 
SP_ASSETS_gset := 
SP_ASSETS_front := 
SP_ASSETS_boot := 
SP_ASSETS_disk := 

# A bank is compiled only when its list has a file that main memory does not.
# SP_SRCS_NAME is set in the Makefile, after it includes banks.mk.
SP_BANK_OBJS =

# Bank game: 16K bank 22, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_game)),$(TMP_DIR)/bank_game.o)
$(TMP_DIR)/bank_game.o: $(call sp_lst_files,src/game/game.lst) $(SP_ASSETS_game) $(DEPS) | dirs
	$(SAY) "  CC    bank game (src/game/game.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_22 --constsegBANK_22 \
		--datasegBANK_22 --bsssegBANK_22 \
		$(SP_SRCS_game) -o$@

# Bank gview: 16K bank 23, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_gview)),$(TMP_DIR)/bank_gview.o)
$(TMP_DIR)/bank_gview.o: $(call sp_lst_files,src/gview/gview.lst) $(SP_ASSETS_gview) $(DEPS) | dirs
	$(SAY) "  CC    bank gview (src/gview/gview.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_23 --constsegBANK_23 \
		--datasegBANK_23 --bsssegBANK_23 \
		$(SP_SRCS_gview) -o$@

# Bank ghud: 16K bank 19, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_ghud)),$(TMP_DIR)/bank_ghud.o)
$(TMP_DIR)/bank_ghud.o: $(call sp_lst_files,src/ghud/ghud.lst) $(SP_ASSETS_ghud) $(DEPS) | dirs
	$(SAY) "  CC    bank ghud (src/ghud/ghud.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_19 --constsegBANK_19 \
		--datasegBANK_19 --bsssegBANK_19 \
		$(SP_SRCS_ghud) -o$@

# Bank gset: 16K bank 13, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_gset)),$(TMP_DIR)/bank_gset.o)
$(TMP_DIR)/bank_gset.o: $(call sp_lst_files,src/gset/gset.lst) $(SP_ASSETS_gset) $(DEPS) | dirs
	$(SAY) "  CC    bank gset (src/gset/gset.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_13 --constsegBANK_13 \
		--datasegBANK_13 --bsssegBANK_13 \
		$(SP_SRCS_gset) -o$@

# Bank front: 16K bank 3, at 0xC000 when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_front)),$(TMP_DIR)/bank_front.o)
$(TMP_DIR)/bank_front.o: $(call sp_lst_files,src/front/front.lst) $(SP_ASSETS_front) $(DEPS) | dirs
	$(SAY) "  CC    bank front (src/front/front.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_3 --constsegBANK_3 \
		--datasegBANK_3 --bsssegBANK_3 \
		$(SP_SRCS_front) -o$@

# Page boot: 8K page 40 (first half of 16K bank 20), at 0xC000 to 0xDFFF when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_boot)),$(TMP_DIR)/page_boot.o)
$(TMP_DIR)/page_boot.o: $(call sp_lst_files,src/boot/boot.lst) $(SP_ASSETS_boot) $(DEPS) | dirs
	$(SAY) "  CC    page boot (src/boot/boot.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_20_L --constsegBANK_20_L \
		--datasegBANK_20_L --bsssegBANK_20_L \
		$(SP_SRCS_boot) -o$@

# Page disk: 8K page 41 (second half of 16K bank 20), at 0xC000 to 0xDFFF when mapped.
SP_BANK_OBJS += $(if $(strip $(SP_SRCS_disk)),$(TMP_DIR)/page_disk.o)
$(TMP_DIR)/page_disk.o: $(call sp_lst_files,src/disk/disk.lst) $(SP_ASSETS_disk) $(DEPS) | dirs
	$(SAY) "  CC    page disk (src/disk/disk.lst)"
	$(Q)$(CC) $(CFLAGS) -c \
		--codesegBANK_20_H --constsegBANK_20_H \
		--datasegBANK_20_H --bsssegBANK_20_H \
		$(SP_SRCS_disk) -o$@
