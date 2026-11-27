#!/bin/sh
# Restore the known-good module on disk; the candidate may remain loaded until reboot.
#
#   wait     at boot: wait up to WAIT_SECONDS (default 300) for the owner to keep the
#            candidate (touch /run/airdrop-test-keep), else restore it and reboot.
#   keep     what the owner runs once the candidate has proven itself: cancels the
#            pending restore for this boot. The candidate stays on disk until `restore`.
#   restore  put the backup back on disk and remove the boot hook (no reboot); does nothing
#            to the module once `keep` was run this boot.
#   restore-force  always put the backup back (manual rollback of a kept candidate).
set -eu
module=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
backup=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko.before-airdrop-test
keepfile=/run/airdrop-test-keep
restore() {
    # After `keep` the candidate is meant to stay: the unit's ExecStop (which runs this
    # when the unit ends) must not undo it. `restore-force` always restores.
    if test -e "$keepfile" && test "${FORCE:-0}" != 1; then
        rm -f /etc/systemd/system/sysinit.target.wants/airdrop-boot-test-rollback.service
        return 0
    fi
    test -s "$backup"
    cp -p "$backup" "$module.restore"
    mv -f "$module.restore" "$module"
    sync
    rm -f /etc/systemd/system/sysinit.target.wants/airdrop-boot-test-rollback.service
}
case "${1:-}" in
    wait)
        i=0
        while [ "$i" -lt "${WAIT_SECONDS:-300}" ]; do
            if test -e "$keepfile"; then
                # Kept: no restore, no reboot. The hook stays removed only if `restore`
                # runs later; remove it now so the next boot does not roll back.
                rm -f /etc/systemd/system/sysinit.target.wants/airdrop-boot-test-rollback.service
                exit 0
            fi
            sleep 1
            i=$((i + 1))
        done
        restore
        reboot
        ;;
    keep) touch "$keepfile" ;;
    restore) restore ;;
    restore-force) FORCE=1 restore ;;
    *) echo 'usage: boot-test-rollback.sh wait|keep|restore|restore-force' >&2; exit 2 ;;
esac
