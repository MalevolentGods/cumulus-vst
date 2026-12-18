import io
import unittest
from tools.host.counters import summarize


class CounterTests(unittest.TestCase):
    def test_ignore_overlapping_rollups_and_resolve_refs(self):
        rows = []
        for i in range(4):
            for name in ("cycle", "l1d_miss_ld_spec", "l1d_miss_st_spec"):
                process = ('<process id="1" fmt="trace_host (123)"/>'
                           if not rows else '<process ref="1"/>')
                rows.append(f'<row><start-time>{i*1000000000}</start-time>'
                            f'<duration>1000000</duration>{process}<uint64>{i}</uint64>'
                            f'<fixed-decimal/><string>{name}</string><boolean>1</boolean></row>')
        rollup = rows[4].replace('>1</boolean>', '>0</boolean>').replace('>1</uint64>', '>99</uint64>')
        def data(parts):
            return io.StringIO('<node>'+''.join(parts)+'</node>')
        result = summarize(data(rows+[rollup]))
        self.assertEqual(result["cycle"], dict(mean=1.5, p50=1, p99=2))
        with self.assertRaises(ValueError):
            summarize(data(rows[:4]+rows[5:]))
