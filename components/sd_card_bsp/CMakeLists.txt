idf_component_register(
  SRCS "sd_card_bsp.c"
  REQUIRES sdmmc
  PRIV_REQUIRES fatfs freertos                
  INCLUDE_DIRS "./")
#REQUIRES fatfs
#PRIV_REQUIRES