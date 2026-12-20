CHECKS += check-vendor-cores
#| the cores a handheld's payload gets (mk/vendor-cores.sh): every core in vendor/cores/, then the
#| builds for its CPU (vendor/cores-<ZYDEV_CPU>/) over them; a device with no config/device file is
#| refused
