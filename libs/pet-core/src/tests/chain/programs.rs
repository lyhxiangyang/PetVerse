//! Check authored physical cells and real phase boundaries independently of
//! action names. The new reunion and invitation shows keep their old lengths.
use crate::{
    action::{
        Capability,
        Event::{self, *},
    },
    pack::{BUNDLED, Pack, QINGYA},
};

#[track_caller]
fn program(p: &Pack, event: Event, number: usize, still: u32, beats: &[(u32, u32)]) {
    let key = p.binding(event).unwrap().clip;
    let clip = &p.clips[key];
    assert_eq!(key + 1, number);
    assert_eq!(p.cells[clip.reduced as usize], still);
    assert!(!clip.looping);
    assert_eq!(clip.frames.len(), beats.len());
    let mut age = 0;
    for &(cell, duration) in beats {
        for (at, left) in [(age, duration), (age + u64::from(duration) - 1, 1)] {
            let (tile, next) = clip.sample(at);
            assert_eq!((p.cells[tile as usize], next), (cell, left));
        }
        age += u64::from(duration);
    }
    assert_eq!(clip.duration, age);
}

#[test]
fn direct_events_and_authored_beats_keep_chain_reunion_and_answers_distinct() {
    let star = Pack::parse(BUNDLED).unwrap();
    let sprout = Pack::parse(QINGYA).unwrap();
    for p in [&star, &sprout] {
        assert_eq!(p.info.schema, 7);
        assert_eq!(p.chains.len(), 2);
        assert_eq!(Event::ALL.len(), 102);
        for event in Event::ALL {
            assert_eq!(p.capability(event), Capability::Direct, "{event:?}");
        }
    }

    program(
        &star,
        ChainPair,
        81,
        253,
        &[(112, 160), (253, 650), (99, 200), (94, 110)],
    );
    program(
        &star,
        ChainRepeat,
        82,
        254,
        &[(148, 120), (254, 520), (150, 160), (135, 220), (94, 100)],
    );
    program(
        &star,
        ReunionCalm,
        83,
        99,
        &[
            (135, 140),
            (99, 340),
            (135, 130),
            (157, 130),
            (159, 100),
            (161, 230),
            (164, 180),
            (166, 130),
            (94, 120),
        ],
    );
    program(
        &star,
        ReunionPlay,
        84,
        138,
        &[
            (136, 100),
            (138, 165),
            (137, 85),
            (179, 55),
            (180, 55),
            (181, 60),
            (182, 55),
            (183, 55),
            (184, 55),
            (185, 55),
            (186, 55),
            (187, 55),
            (188, 65),
            (94, 85),
        ],
    );

    program(
        &sprout,
        ChainPair,
        93,
        204,
        &[(202, 175), (203, 215), (204, 530), (7, 140), (6, 110)],
    );
    program(
        &sprout,
        ChainRepeat,
        94,
        206,
        &[
            (205, 170),
            (206, 390),
            (207, 275),
            (4, 90),
            (5, 90),
            (6, 115),
        ],
    );
    program(
        &sprout,
        ReunionCalm,
        50,
        208,
        &[(78, 170), (47, 220), (208, 520), (47, 250), (6, 140)],
    );
    program(
        &sprout,
        ReunionPlay,
        95,
        209,
        &[
            (78, 145),
            (209, 310),
            (79, 140),
            (80, 185),
            (79, 125),
            (6, 95),
        ],
    );
    program(
        &sprout,
        AnswerCozy,
        69,
        210,
        &[(81, 190), (139, 310), (210, 570), (139, 215), (6, 170)],
    );
    program(
        &sprout,
        AnswerLook,
        72,
        212,
        &[
            (140, 200),
            (211, 325),
            (212, 380),
            (211, 135),
            (102, 130),
            (6, 110),
        ],
    );
    program(
        &sprout,
        AnswerTap,
        73,
        213,
        &[
            (4, 95),
            (3, 125),
            (213, 260),
            (3, 115),
            (213, 270),
            (4, 95),
            (5, 90),
            (6, 105),
        ],
    );
    program(
        &sprout,
        AnswerStretch,
        29,
        53,
        &[(52, 300), (48, 210), (53, 640), (47, 260), (6, 150)],
    );
}
