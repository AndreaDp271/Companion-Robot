package app.nesson1

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import javax.xml.parsers.DocumentBuilderFactory

class TrackTest {
    // t=1767225600 (2026-01-01T00:00:00Z), lat 45.6712345, lon -11.9270001, alt -3
    private val row = "00b95569" + "99e0381b" + "8f15e4f8" + "fdff"

    @Test fun parsesFirmwareRow() {
        val p = Track.parsePoints(row + row)!!
        assertEquals(2, p.size)
        assertEquals(1767225600L, p[1].time)
        assertEquals(45.6712345, p[1].lat, 1e-9)
        assertEquals(-11.9270001, p[1].lon, 1e-9)
        assertEquals(-3, p[1].alt)
        assertNull(Track.parsePoints(row.dropLast(2)))
        assertNull(Track.parsePoints(""))
    }

    @Test fun gpxIsValidXmlAndSplitsGaps() {
        val a = Track.parsePoints(row)!![0]
        val xml = Track.gpx(listOf(a, a.copy(time = a.time + 30), a.copy(time = a.time + 300)))
        val doc = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(xml.byteInputStream())
        assertEquals(2, doc.getElementsByTagName("trkseg").length)
        assertEquals(3, doc.getElementsByTagName("trkpt").length)
        assertEquals("2026-01-01T00:00:00Z", doc.getElementsByTagName("time").item(0).textContent)
        assertEquals("45.6712345", doc.getElementsByTagName("trkpt").item(0).attributes.getNamedItem("lat").nodeValue)
    }
}
