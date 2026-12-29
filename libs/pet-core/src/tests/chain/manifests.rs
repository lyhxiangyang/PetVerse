use super::*;

#[test]
fn both_schema_versions_allow_no_chain_without_granting_ends() {
    for bytes in [super::super::GRID_A, super::super::GRID_B] {
        for schema in [6, 7] {
            let mut v: Value = serde_json::from_slice(bytes).unwrap();
            v["schema"] = json!(schema);
            let p = Pack::parse(&serde_json::to_vec(&v).unwrap()).unwrap();
            assert_eq!(p.info.schema, schema);
            assert!(p.chains.is_empty());
            let h = Replay::preview(&v);
            h.command(13);
            enable(&h);
            h.step(1000);
            empty(&h);
        }
    }
}
