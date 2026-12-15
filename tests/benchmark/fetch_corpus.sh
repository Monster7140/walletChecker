#!/bin/sh
# Clone the benchmark corpus at the commits the ground truth and labels were written for.
# Needs network once; afterwards the folder can be copied to an offline PC.
# usage: tests/benchmark/fetch_corpus.sh [target-dir]   (default: ./corpus)
set -e
DIR="${1:-corpus}"
mkdir -p "$DIR"
fetch() { # name url commit
  if [ ! -d "$DIR/$1/.git" ]; then git clone --quiet "$2" "$DIR/$1"; fi
  git -C "$DIR/$1" checkout --quiet "$3"
  echo "$1 @ $3"
}
fetch ovaa                       https://github.com/oversecured/ovaa                       78e4de814c9117bca77221620659b90010281509
fetch Android-InsecureBankv2     https://github.com/dineshshetty/Android-InsecureBankv2    3c8cc3a3ce45ed56d0f58f236b541b41f992e51f
fetch diva-android               https://github.com/payatu/diva-android                    2bb63b531ba66c22563ac0911973389e2a0cb723
fetch allsafe-android            https://github.com/t0thkr1s/allsafe-android               c7329155cbbd0a2079a48bbfcaa23a6666899ee9
fetch sieve                      https://github.com/WithSecureLabs/sieve                   7e891c1571836917b8b015150d9d328f97be0c60
fetch MASTG-Hacking-Playground   https://github.com/OWASP/MASTG-Hacking-Playground         db219a1011e6735cf0c6c08ba929a27ef40e1873
fetch bitcoin-wallet             https://github.com/schildbach/bitcoin-wallet              dcc3b208b255ec7ef18737d52b776dfbbe4f7305
fetch mifos-mobile               https://github.com/openMF/mifos-mobile                    52cb1a808d385f9e5239e8717da3008d5606bef0
fetch mobile-wallet              https://github.com/openMF/mobile-wallet                   aadd0616dadc305166d30d9880a9ab233e5284f5
fetch unstoppable-wallet-android https://github.com/horizontalsystems/unstoppable-wallet-android 61104a4382cbe9f20a89446b94d62b653dae9767
