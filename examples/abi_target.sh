# Sourced by the ABI probes. Run only translated host-side test executables
# through this optional wrapper, never the PowerPC reference or native tools.
hb_abi_run() {
    if [[ -n "${HB_ABI_TEST_RUNNER:-}" ]];then
        "$HB_ABI_TEST_RUNNER" "$@"
    else
        "$@"
    fi
}
