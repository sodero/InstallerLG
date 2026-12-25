# The answers of a test.cli.* suite on standard input, each one ending with a
# '|' that becomes a newline: "2|" is '2' and Enter, "|" Enter alone. Empty for
# other suites.
answers()
{
    printf '%s' "$inp" | tr '|' '\n'
}

run()
{
    export _INSTALLER_LG_=yes
    instfile=`mktemp Installer.tmp.XXXXXX`
    printf '%b\n' "$1" > $instfile
    ansfile=`mktemp Installer.tmp.XXXXXX`
    answers > $ansfile

    which gstat > /dev/null 2>&1
    if [ $? -eq 0 ]; then
        alias stat='gstat'
    fi

    which valgrind > /dev/null 2>&1
    if [ $? -eq 0 ] && [ -z "${LG_SMOKE}" ] && [ -z "${LG_MASSIF}" ]; then
        l=`mktemp leak.tmp.XXXXXX`
        # Valgrind writes to its own file, so that standard error, where
        # errors go, is in the output where it was written, as without it.
        o=`valgrind --log-file=$l --track-fds=yes --errors-for-leak-kinds=all --leak-check=full --show-leak-kinds=all --track-origins=yes --error-exitcode=1 $prg $instfile $nogui 2>&1 < $ansfile`
        if [ $? -ne 0 ]; then
            s=`mktemp leak.tmp.XXXXXX`
            cat $l | sed -r 's/==[0-9]+/;==/g' >> $s
            cat $instfile >> $s
            return 2
        fi
        rm $l
    else
        o=`$prg $instfile $nogui 2>&1 < $ansfile`
    fi
    rm $instfile $ansfile
    o=`echo $o | tr -d '\r\n'`
    if [ "$OSTYPE" = "msys" ]; then o=`echo $o | xargs`; fi
    # An expected output that starts with '~' is compared as a sorted list of
    # words: for output whose order is the file system's, such as the files
    # (copyfiles) lists, which come in the order the directory is read.
    exp=$2
    case $exp in
        \~*)
            exp=`printf '%s' "${exp#\~}" | tr ' ' '\n' | LC_ALL=C sort | tr '\n' ' '`
            o=`printf '%s' "$o" | tr ' ' '\n' | LC_ALL=C sort | tr '\n' ' '` ;;
    esac
    if [ "$o" = "$exp" ]; then
        return 1
    else
        l=`mktemp err.tmp.XXXXXX`
        suite=`basename "$4"`
        echo "; $suite:$3" > $l
        echo $1 >> $l
        echo "; Actual result [$o]" >> $l
        echo "; Expected result [$2]" >> $l
        echo "" >> $l
        return 0
    fi
}

evl()
{
    ret=1
    pre=`echo "$2" | sed -e 's/.*\"\(.*\)\",\".*\",\".*\".*$/\1/'`
    inf=`echo "$2" | sed -e 's/.*\".*\",\"\(.*\)\",\".*\".*$/\1/'`
    pst=`echo "$2" | sed -e 's/.*\".*\",\".*\",\"\(.*\)\".*$/\1/'`
    # In test.cli.* suites there are four fields: the command before, the
    # answers, the output and the command after. The installer runs with the
    # NOGUI switch, the text based user interface. The output may have quotes
    # of its own: the command before and the answers end at the first '","',
    # the output at the last.
    inp=
    nogui=
    case `basename "$4"` in
        test.cli.*)
            fld=${2#*\"}
            pre=${fld%%\",\"*}
            fld=${fld#*\",\"}
            inp=${fld%%\",\"*}
            fld=${fld#*\",\"}
            inf=${fld%\",\"*}
            pst=${fld##*\",\"}
            pst=${pst%\"*}
            nogui=NOGUI ;;
    esac
    if [ -n "$pre" ]; then
        eval "$pre"
        if [ $? -ne 0 ]; then
            echo "In line $3 ERR:$pre"
            return 0
        fi
    fi
    run "$1 ; [$pre ; $pst]" "$inf" "$3" "$4"
    ret=$?
    if [ -n "$pst" ]; then
        eval "$pst"
        if [ $? -ne 0 ]; then
            echo "In line $3 FAIL/ERR:$pst"
            if [ $ret -eq 1 ]; then
                ret=0
            fi
        fi
    fi
    which valgrind > /dev/null 2>&1
    if [ $? -eq 0 ] && [ -n "${LG_MASSIF}" ]; then
        if [ -n "$pre" ]; then
            eval "$pre" 2>&1
        fi
        instfile=`mktemp Installer.tmp.XXXXXX`
        massfile=`mktemp massif.out.XXXXXX`
        echo "$1 ; [$pre ; $pst]" > $instfile
        answers | valgrind --tool=massif --massif-out-file=$massfile --stacks=yes $prg $instfile $nogui > /dev/null 2>&1
        snip=$(echo $1 | tr -d '.' | tr '/' '_' | tr -d '"' | tr -d '\r\n')
        sed -i "s/mem_stacks_B=/$snip mem_stacks_B=/g" $massfile
        sed -i "s/mem_heap_B=/$snip mem_heap_B=/g" $massfile
        if [ -n "$pst" ]; then
            eval "$pst" 2>&1
        fi
    fi
    return $ret
}

prg=$1
tst=$2
nfl=0
nok=0

# LG_SHARD=k/n runs part k of n of the suites, for CI's parallel jobs. Each
# file goes, the largest first, to the part with the fewest tests so far, so
# that the parts take about as long.
files=`ls -t $tst/test.*`
if [ -n "${LG_SHARD}" ]; then
    files=$(for f in $tst/test.*; do
        printf '%s %s\n' "$(awk -F';' '$1 ~ /[^ \t]/' "$f" | wc -l)" "$f"
    done | sort -k1,1nr -k2,2 | awk -v s="${LG_SHARD}" '
        BEGIN { split(s, a, "/"); k = a[1]; n = a[2] }
        { m = 1; for(i = 2; i <= n; i++) if(b[i] < b[m]) m = i; b[m] += $1; if(m == k) print $2 }')
fi
for f in $files;
do
    tno=0
    echo "-> $f"
    while read -r l;
    do
       p=`echo "$l" | sed -e 's/;.*$//'`
       r=`echo "$l" | sed -e 's/.*;//'`
       if [ ! -z "$p" ]; then
           tno=$(( $tno + 1 ))
           evl "$p" "$r" "$tno" "$f"
           s=$?
           p=$(echo $p | tr '\r\n' ' ')
           if [ $s -eq 2 ]; then
               echo "LEAK -> $p"
               nok=$(( $nok + 1 ))
               exit 1
           elif [ $s -eq 1 ]; then
               echo "OK -> $p" 
               nok=$(( $nok + 1 ))
           elif [ $s -eq 0 ]; then
               if [ ! -z "${LG_FAIL}" ]; then
                   echo "IGNORE -> $p"
                   nok=$(( $nok + 1 ))
               else
                   echo "FAIL -> $p"
                   nfl=$(( $nfl + 1 ))
               fi
           fi
       fi
    done < $f
done
tot=$(( $nok + $nfl ))
echo "--------------------------------------------"
if [ $nfl -eq 0 ]; then
    echo "All $tot test(s) passed"
else
    echo "$nfl test(s) failed"
    echo "$nok test(s) passed"
fi
echo "--------------------------------------------"

which valgrind > /dev/null 2>&1
if [ $? -eq 0 ] && [ -n "${LG_MASSIF}" ]; then
    echo Peak stack in $(grep -h mem_stacks_B massif.out.* | sort -h -k 2 -t '=' | tail -1 | sed -e 's/mem_stacks_B=//') bytes
    echo Peak heap in $(grep -h mem_heap_B massif.out.* | sort -h -k 2 -t '=' | tail -1 | sed -e 's/mem_heap_B=//') bytes
    rm -f massif.out.*
fi

exit $nfl
